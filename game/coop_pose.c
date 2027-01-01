/* coop_pose.c: PC-only. (game/coop_pose.h) The file's layout is RelocFile's, RelocEntry's and PoolNodeKey's (core/game.h). */
#include <math.h>
#include <string.h>

#include "coop_arm.h"
#include "coop_bones.h"
#include "coop_leg.h"
#include "coop_pose.h"
#include "coop_trunk.h"

#define FILE_HEAD 0x10u
#define NODE_BYTES 0x40u
#define KEY_BYTES 0x80u
#define PI 3.14159265f
#define ANGLE_MOST 100.0f  /* a stance's angles and places are far below these; more is a broken file */
#define PLACE_MOST 10000.0f
#define LOOK_MOST 1.1f /* radians, as the game lets its player */
#define EASE_SECONDS 0.07f
#define MOTION_RATE 30.0f    /* a weapon's motion's frames a second */
#define RECOIL_FRAMES 15.0f
#define GATHERS 0.5f          /* of the time until a blow strikes, what bringing the weapon round from the last one's end takes: a heavy one's is long */
#define CARRY_SECONDS 0.16f   /* what bringing a heavy weapon up takes, or letting it down */
#define CAST_RAISES 1.6f      /* (radians) the left arm */
#define CHEST_BACK 0.45f     /* of the hips' turn towards where it goes, what the chest takes back towards where it looks */


static uint32_t get32(const uint8_t *at) {
    uint32_t v;
    memcpy(&v, at, 4);
    return v;
}

static int read_vector(const uint8_t *at, float most, float out[3]) {
    int i;

    memcpy(out, at, 12);
    for (i = 0; i < 3; i++) {
        if (!(fabsf(out[i]) < most)) { /* (a NaN too) */
            return 0;
        }
    }
    return 1;
}

static int read_key(const uint8_t *at, CoopPoseKey *key) {
    key->frame = (float)(get32(at) & 0xFFFF);
    key->length = (float)(get32(at) >> 16);
    return read_vector(at + 0x10, PLACE_MOST, key->move) && read_vector(at + 0x20, PLACE_MOST, key->move_in) &&
           read_vector(at + 0x30, PLACE_MOST, key->move_out) && read_vector(at + 0x40, ANGLE_MOST, key->turn) &&
           read_vector(at + 0x50, ANGLE_MOST, key->turn_in) && read_vector(at + 0x60, ANGLE_MOST, key->turn_out);
}

typedef struct {
    uint32_t node; /* its offset; 0: none */
    int parent;
} Waiting;

int CoopSkeleton_Read(const uint8_t *file, size_t size, CoopSkeleton *skeleton) {
    Waiting waiting[2 * COOP_POSE_BONES + 1];
    uint8_t read[COOP_POSE_BONES] = {0};
    int left = 0, done = 0;

    memset(skeleton, 0, sizeof(*skeleton));
    if (size < FILE_HEAD + NODE_BYTES || size > 0x100000) {
        return 0;
    }
    skeleton->frames = get32(file + 12);
    if (skeleton->frames == 0 || skeleton->frames > 0xFFFF) {
        return 0;
    }
    waiting[left++] = (Waiting){FILE_HEAD, -1};
    while (left > 0) {
        const Waiting at = waiting[--left];
        const uint8_t *node;
        uint32_t keys, count, bone, i;

        if (at.node == 0) {
            continue;
        }
        if (at.node > size - NODE_BYTES || done == COOP_POSE_BONES) {
            return 0; /* (a node met twice would be one bone too many) */
        }
        node = file + at.node;
        count = get32(node) & 0xFFFF;
        bone = get32(node + 4) & 0xFFFF;
        keys = get32(node + 0x30);
        if (bone >= COOP_POSE_BONES || read[bone] || count == 0 || count > COOP_POSE_KEYS || keys > size || (size - keys) / KEY_BYTES < count) {
            return 0;
        }
        for (i = 0; i < count; i++) {
            if (!read_key(file + keys + i * KEY_BYTES, &skeleton->bones[bone].keys[i])) {
                return 0;
            }
        }
        read[bone] = 1;
        skeleton->bones[bone].key_count = count;
        skeleton->bones[bone].parent = at.parent;
        skeleton->order[done++] = (uint8_t)bone;
        waiting[left++] = (Waiting){get32(node + 0x3C), at.parent};
        waiting[left++] = (Waiting){get32(node + 0x38), (int)bone};
    }
    return done == COOP_POSE_BONES;
}

/* ---- What an act adds to the stance ------------------------------------------------------------- */

static float ramp(float t, float from, float to) {
    float x = (t - from) / (to - from);
    x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    return x * x * (3.0f - 2.0f * x);
}

/* the arm lifted over the shoulder, then brought down and across with the chest behind it */
static void swing(CoopMove *to, float t) {
    float up = ramp(t, 0.0f, 0.16f) * (1.0f - ramp(t, 0.18f, 0.30f));
    float down = ramp(t, 0.18f, 0.30f) * (1.0f - ramp(t, 0.42f, 0.65f));

    to->turn[RIGHT_SHOULDER][0] = -2.5f * up - 0.9f * down;
    to->turn[RIGHT_SHOULDER][2] = 0.3f * up - 0.5f * down;
    to->turn[RIGHT_FOREARM][0] = -0.6f * up + 0.5f * down;
    to->turn[CHEST][1] = -0.35f * up + 0.5f * down;
    to->turn[WAIST][0] = 0.22f * down;
    to->lift = -3.0f * down;
}

static void cast(CoopMove *to, float t) {
    float out = ramp(t, 0.0f, 0.2f) * (1.0f - ramp(t, 0.5f, 0.8f));

    to->turn[LEFT_SHOULDER][0] = -CAST_RAISES * out;
    to->turn[LEFT_FOREARM][0] = 0.5f * out;
    to->turn[LEFT_HAND][0] = -0.6f * out;
    to->turn[CHEST][1] = -0.25f * out;
}

static void flinch(CoopMove *to, float t) {
    float back = ramp(t, 0.0f, 0.08f) * (1.0f - ramp(t, 0.15f, 0.45f));

    to->turn[WAIST][0] = -0.35f * back;
    to->turn[NECK][0] = 0.3f * back;
    to->turn[RIGHT_SHOULDER][2] = 0.3f * back;
    to->turn[LEFT_SHOULDER][2] = -0.3f * back;
}

static void fall(CoopMove *to, float t) {
    float knees = ramp(t, 0.0f, 0.35f), down = ramp(t, 0.25f, 0.9f);

    to->turn[RIGHT_THIGH][0] = -0.7f * knees * (1.0f - down) - 0.15f * down;
    to->turn[LEFT_THIGH][0] = -0.7f * knees * (1.0f - down);
    to->turn[RIGHT_SHIN][0] = 1.3f * knees * (1.0f - down) + 0.35f * down;
    to->turn[LEFT_SHIN][0] = 1.3f * knees * (1.0f - down);
    to->turn[RIGHT_SHOULDER][2] = 0.6f * down;
    to->turn[LEFT_SHOULDER][2] = -0.5f * down;
    to->turn[NECK][0] = 0.25f * down;
    to->lift = -25.0f * knees * (1.0f - down) + 14.0f * down; /* (lying, its back is this far from its middle) */
    to->pitch = -PI / 2.0f * down;
}

static int has_swing(const CoopSkeleton *skeleton) {
    return skeleton->swing.ready;
}

static float act_seconds(uint8_t act) {
    switch (act) {
    case COOP_ACT_ATTACK: return 0.65f;
    case COOP_ACT_RECOIL: return RECOIL_FRAMES / MOTION_RATE;
    case COOP_ACT_CAST: return 0.8f;
    case COOP_ACT_HURT: return 0.45f;
    case COOP_ACT_LOOSE: return 0.5f;
    default: return 0.0f; /* until another begins */
    }
}

static void act_target(const CoopMove *move, const CoopSkeleton *skeleton, float t, CoopMove *to) {
    memset(to, 0, sizeof(*to));
    switch (move->act) {
    case COOP_ACT_ATTACK:
        if (!has_swing(skeleton)) {
            swing(to, t);
        }
        break;
    case COOP_ACT_CAST: cast(to, t); break;
    case COOP_ACT_HURT: flinch(to, t); break;
    case COOP_ACT_DOWN: fall(to, t); break;
    default: break;
    }
}

void CoopMove_Begin(CoopMove *move, uint8_t act) {
    move->act = act < COOP_ACT_COUNT ? act : COOP_ACT_NONE;
    move->act_frame = 0;
    move->swing_from = move->swing;
    move->struck_frame = move->swing_frame;
    move->swing_frame = 0.0f;
    move->told_frame = COOP_FRAME_NOT_TOLD;
}

void CoopMove_Told(CoopMove *move, float frame) {
    move->told_frame = frame;
}

void CoopMove_Look(CoopMove *move, float up) {
    move->told_look = fminf(fmaxf(up, -LOOK_MOST), LOOK_MOST);
}

/* ---- The weapon's motion --------------------------------------------------------------------------- */

/* One step on through it: at its own pace, or a little faster or slower to where its player's is */
static void swing_on(CoopMove *move, float frames) {
    float behind = move->told_frame - move->swing_frame, pace = 1.0f;

    if (move->told_frame != COOP_FRAME_NOT_TOLD && fabsf(behind) > 1.0f) {
        pace = fminf(fmaxf(1.0f + 0.4f * (behind > 0.0f ? behind - 1.0f : behind + 1.0f), 0.0f), 2.5f);
    }
    move->swing_frame += frames * pace;
}

/* where the act takes the figure; how many frames it takes to go over to that from where the last one left it */
static float swing_target(const CoopMove *move, const CoopSwing *swing, CoopSwingPose *to) {
    static const CoopSwingPose stance;
    float frame = move->swing_frame;

    *to = stance;
    switch (move->act) {
    case COOP_ACT_ATTACK:
        CoopSwing_Pose(swing, COOP_SWING_STRIKE, frame, to);
        return fmaxf(8.0f, GATHERS * swing->hit.from);
    case COOP_ACT_AIM:
        CoopSwing_Pose(swing, COOP_SWING_AIM, frame, to);
        return 8.0f;
    case COOP_ACT_LOOSE:
        CoopSwing_Pose(swing, COOP_SWING_LOOSE, frame, to);
        return 3.0f;
    case COOP_ACT_RECOIL: /* thrown back the way it came, then let down */
        CoopSwing_Pose(swing, COOP_SWING_STRIKE, move->struck_frame - 4.5f * ramp(frame, 0.0f, 4.0f), to);
        CoopSwing_Blend(&stance, 0.0f, to, 1.0f - ramp(frame, 3.0f, RECOIL_FRAMES), to);
        return 2.0f;
    default:
        return 10.0f;
    }
}

static int swing_over(const CoopMove *move, const CoopSwing *swing) {
    switch (move->act) {
    case COOP_ACT_ATTACK: return move->swing_frame >= CoopSwing_Length(swing, COOP_SWING_STRIKE);
    case COOP_ACT_LOOSE: return move->swing_frame >= CoopSwing_Length(swing, COOP_SWING_LOOSE);
    default: return 0;
    }
}

static void swing_step(CoopMove *move, const CoopSwing *swing, float frames) {
    CoopSwingPose to;
    float over, left;

    swing_on(move, frames);
    if (swing_over(move, swing)) {
        CoopMove_Begin(move, COOP_ACT_NONE);
    }
    over = swing_target(move, swing, &to);
    left = 1.0f - ramp(move->swing_frame, 0.0f, over);
    /* (a blow and an aim begin at the stance themselves; the others where the figure already is) */
    CoopSwing_Blend(&move->swing_from, left, &to, move->act == COOP_ACT_ATTACK || move->act == COOP_ACT_AIM ? 1.0f : 1.0f - left, &move->swing);
}

static void stance_feet(const CoopSkeleton *skeleton, CoopFootHome homes[COOP_FEET]);

void CoopMove_Step(CoopMove *move, const CoopSkeleton *skeleton, const float travel[3], float facing, float frames_a_second) {
    float t = (float)move->act_frame / frames_a_second, most = act_seconds(move->act);
    float ease = 1.0f - expf(-1.0f / (EASE_SECONDS * frames_a_second));
    CoopFootHome homes[COOP_FEET];
    CoopGaitPose gait;
    CoopMove to;
    int i, axis;

    if (most > 0.0f && t >= most && !((move->act == COOP_ACT_ATTACK || move->act == COOP_ACT_LOOSE) && has_swing(skeleton))) {
        CoopMove_Begin(move, COOP_ACT_NONE);
        t = 0.0f;
    }
    move->look += (move->told_look - move->look) * ease;
    if (has_swing(skeleton)) {
        swing_step(move, &skeleton->swing, MOTION_RATE / frames_a_second);
    }
    act_target(move, skeleton, t, &to);
    for (i = 0; i < COOP_POSE_BONES; i++) {
        for (axis = 0; axis < 3; axis++) {
            move->turn[i][axis] += (to.turn[i][axis] - move->turn[i][axis]) * ease;
        }
    }
    move->busy += ((move->act != COOP_ACT_NONE ? 1.0f : 0.0f) - move->busy) * ease;
    move->lift += (to.lift - move->lift) * ease;
    move->pitch += (to.pitch - move->pitch) * ease;
    move->act_frame++;
    move->stance_frame = skeleton->frames > 1 ? (move->stance_frame + 1) % (skeleton->frames - 1) : 0;
    stance_feet(skeleton, homes);
    CoopGait_Step(&move->gait, homes, travel, facing, 1.0f / frames_a_second);
    CoopSway_Step(&move->sway, &move->gait, 1.0f / frames_a_second);
    CoopGait_Pose(&move->gait, homes, &gait);
    move->carried += (gait.pace - move->carried) * (1.0f - expf(-1.0f / (CARRY_SECONDS * frames_a_second)));
}

/* ---- The bones ---------------------------------------------------------------------------------- */

static float hermite(float a, float b, float out_a, float in_b, float t) {
    float t2 = t * t, t3 = t2 * t;
    return a * (2.0f * t3 - 3.0f * t2 + 1.0f) + b * (3.0f * t2 - 2.0f * t3) + out_a * (t3 - 2.0f * t2 + t) + in_b * (t3 - t2);
}

/* a bone of the stance at a frame (PoolNode_Pose): its place on its parent and its angles */
static void stance_bone(const CoopSkeleton *skeleton, int bone, float frame, float move[3], float turn[3]) {
    const CoopPoseKey *keys = skeleton->bones[bone].keys, *next;
    uint32_t last = skeleton->bones[bone].key_count - 1, i = 0;
    float t = 0.0f;
    int axis;

    while (i < last && frame >= keys[i].frame + keys[i].length) {
        i++;
    }
    next = &keys[i < last ? i + 1 : i];
    if (i < last && keys[i].length > 0.0f) {
        t = fminf(fmaxf((frame - keys[i].frame) / keys[i].length, 0.0f), 1.0f);
    }
    for (axis = 0; axis < 3; axis++) {
        move[axis] = hermite(keys[i].move[axis], next->move[axis], keys[i].move_out[axis], next->move_in[axis], t);
        turn[axis] = hermite(keys[i].turn[axis], next->turn[axis], keys[i].turn_out[axis], next->turn_in[axis], t);
    }
}

/* Turned about x, then z, then y, and moved: m[0..3] is where the x axis goes, and so on */
static void place_matrix(const float turn[3], const float move[3], float m[16]) {
    float sx = sinf(turn[0]), cx = cosf(turn[0]), sy = sinf(turn[1]), cy = cosf(turn[1]), sz = sinf(turn[2]), cz = cosf(turn[2]);
    const float axes[3][3] = {{cz, sz, 0.0f}, {-sz * cx, cz * cx, sx}, {sz * sx, -cz * sx, cx}}; /* x, then z */
    int i;

    memset(m, 0, 16 * sizeof(float));
    for (i = 0; i < 3; i++) {
        m[i * 4] = axes[i][0] * cy + axes[i][2] * sy;
        m[i * 4 + 1] = axes[i][1];
        m[i * 4 + 2] = -axes[i][0] * sy + axes[i][2] * cy;
        m[12 + i] = move[i];
    }
    m[15] = 1.0f;
}

static void multiply(const float parent[16], const float child[16], float out[16]) {
    int i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            out[i * 4 + j] = child[i * 4] * parent[j] + child[i * 4 + 1] * parent[4 + j] + child[i * 4 + 2] * parent[8 + j] + child[i * 4 + 3] * parent[12 + j];
        }
    }
}

/* the bones with these turns on top of the stance, and the hips moved and tipped over */
static void chain(const CoopSkeleton *skeleton, float frame, const float turns[COOP_POSE_BONES][3], const float hips[3], float pitch,
                  float bones[COOP_POSE_BONES][16]) {
    const float tip_turn[3] = {pitch, 0.0f, 0.0f}, nowhere[3] = {0.0f, 0.0f, 0.0f};
    float tip[16];
    int i, axis;

    place_matrix(tip_turn, nowhere, tip);
    for (i = 0; i < COOP_POSE_BONES; i++) {
        int bone = skeleton->order[i], parent = skeleton->bones[bone].parent;
        float place[3], turn[3], local[16];

        stance_bone(skeleton, bone, frame, place, turn);
        for (axis = 0; axis < 3; axis++) {
            turn[axis] += turns[bone][axis];
        }
        place_matrix(turn, place, local);
        if (parent >= 0) {
            multiply(bones[parent], local, bones[bone]);
            continue;
        }
        /* the hips: what tips the figure over turns it about them, and they come down with it */
        local[12] = local[13] = local[14] = 0.0f;
        multiply(tip, local, bones[bone]);
        bones[bone][12] = place[0] + hips[0];
        bones[bone][13] = place[1] * cosf(pitch) + hips[1];
        bones[bone][14] = place[2] + hips[2];
    }
    CoopHandle_Seat(&skeleton->handle, bones);
}

/* ---- The legs, to where the feet are ---------------------------------------------------------------- */

typedef struct {
    int thigh, shin, foot;
} LegBones;

static const LegBones legs[COOP_FEET] = {{RIGHT_THIGH, RIGHT_SHIN, RIGHT_FOOT}, {LEFT_THIGH, LEFT_SHIN, LEFT_FOOT}};

static void stance_chain(const CoopSkeleton *skeleton, float bones[COOP_POSE_BONES][16]) {
    static const float still[COOP_POSE_BONES][3], nowhere[3];

    chain(skeleton, 0.0f, still, nowhere, 0.0f, bones);
}

static float yaw_of(const float bone[16]) {
    return atan2f(bone[8], bone[10]);
}

static void stance_feet(const CoopSkeleton *skeleton, CoopFootHome homes[COOP_FEET]) {
    float bones[COOP_POSE_BONES][16];
    int i;

    stance_chain(skeleton, bones);
    for (i = 0; i < COOP_FEET; i++) {
        const float *foot = bones[legs[i].foot];
        memcpy(homes[i].ankle, foot + 12, sizeof(homes[i].ankle));
        homes[i].yaw = yaw_of(foot);
    }
}

/* the foot as it is in the stance, turned to where it points now and rolled about its own side */
static void turn_foot(float foot[16], const float stance[16], float pitch, float yaw) {
    const float back[3] = {0.0f, -yaw_of(stance), 0.0f}, on[3] = {pitch, yaw, 0.0f}, nowhere[3] = {0.0f, 0.0f, 0.0f};
    float square[16], flat[16], turned[16];

    place_matrix(back, nowhere, square);
    multiply(square, stance, flat);
    place_matrix(on, nowhere, square);
    multiply(square, flat, turned);
    memcpy(foot, turned, 12 * sizeof(float));
}

static void turn_level(float way[3], float yaw) {
    float x = way[0], z = way[2];

    way[0] = x * cosf(yaw) + z * sinf(yaw);
    way[2] = z * cosf(yaw) - x * sinf(yaw);
}

/* `hips_yaw`: how far a weapon's motion has turned the hips */
static void place_leg(const LegBones *leg, const float stance[COOP_POSE_BONES][16], const CoopGaitPose *pose, int i, float grip, float hips_yaw,
                      float bones[COOP_POSE_BONES][16]) {
    float *thigh = bones[leg->thigh], *shin = bones[leg->shin], *foot = bones[leg->foot];
    float stance_way[3], way[3], ankle[3], points = pose->hips_turn + 0.5f * remainderf(pose->foot_yaw[i] - pose->hips_turn, 2.0f * PI);
    int axis;

    CoopLeg_KneeWay(stance[leg->thigh], stance[leg->shin], stance[leg->foot], stance_way);
    /* (a knee goes over its toes, or between them and where the hips point) */
    turn_level(stance_way, 0.3f * hips_yaw + 0.7f * remainderf(pose->foot_yaw[i] - yaw_of(stance[leg->foot]), 2.0f * PI));
    way[0] = -sinf(points);
    way[1] = 0.0f;
    way[2] = -cosf(points);
    for (axis = 0; axis < 3; axis++) {
        way[axis] = stance_way[axis] * (1.0f - pose->pace) + 20.0f * way[axis] * (pose->pace + 0.02f);
        ankle[axis] = foot[12 + axis] + (pose->ankle[i][axis] - foot[12 + axis]) * grip;
    }
    if (grip > 0.5f) {
        turn_foot(foot, stance[leg->foot], pose->foot_pitch[i], pose->foot_yaw[i]);
    }
    CoopLeg_Reach(thigh, shin, foot, ankle, way);
}

/* How much lower the hips must be for the standing legs to reach their feet */
static float drop_to_reach(const CoopMove *move, const CoopGaitPose *pose, const float bones[COOP_POSE_BONES][16]) {
    float drop = 0.0f;
    int i;

    for (i = 0; i < COOP_FEET; i++) {
        const float *hip = bones[legs[i].thigh] + 12, *knee = bones[legs[i].shin] + 12, *heel = bones[legs[i].foot] + 12, *to = pose->ankle[i];
        float length = hypotf(hypotf(knee[0] - hip[0], knee[1] - hip[1]), knee[2] - hip[2]) + hypotf(hypotf(heel[0] - knee[0], heel[1] - knee[1]), heel[2] - knee[2]);
        float across = hypotf(to[0] - hip[0], to[2] - hip[2]), reach = 0.985f * length;
        float need = to[1] - hip[1] - sqrtf(fmaxf(0.0f, reach * reach - across * across));

        /* (less of a foot that is leaving or coming, so that the hips do not jump) */
        if (move->gait.feet[i].lifted) {
            float swing = move->gait.feet[i].swing;
            need *= fmaxf(0.0f, 1.0f - 4.0f * fminf(swing, 1.0f - swing));
        }
        drop = fmaxf(drop, need);
    }
    return fminf(drop, 20.0f);
}

/* (a skeleton from a mod may have its legs elsewhere) */
static int has_legs(const CoopSkeleton *skeleton) {
    int i;

    for (i = 0; i < COOP_FEET; i++) {
        if (skeleton->bones[legs[i].thigh].parent != HIPS || skeleton->bones[legs[i].shin].parent != legs[i].thigh ||
            skeleton->bones[legs[i].foot].parent != legs[i].shin) {
            return 0;
        }
    }
    return 1;
}

static void add(float turn[3], const float more[3], float part) {
    int axis;

    for (axis = 0; axis < 3; axis++) {
        turn[axis] += more[axis] * part;
    }
}

/* a turn given as the hips see it, for a bone turned by yaw against them */
static void add_tipped(float turn[3], const float more[3], float yaw, float part) {
    float s = sinf(yaw), c = cosf(yaw);

    turn[0] += (more[0] * c - more[2] * s) * part;
    turn[1] += more[1] * part;
    turn[2] += (more[0] * s + more[2] * c) * part;
}

/* 0 to 1: how far the stance itself has the weapon up, its elbow bent */
static float held_high(const CoopSkeleton *skeleton) {
    return ramp(-skeleton->bones[RIGHT_FOREARM].keys[0].turn[0], 0.9f, 1.5f);
}

/* an arm let down from the stance to hang at the side, and swung. One held high keeps to the stance: it is a guard, or
   one of two hands on a weapon, which the left keeps to when the right does */
static void add_arm(const CoopSkeleton *skeleton, const CoopSwayPose *sway, int side, float part, float turns[COOP_POSE_BONES][3]) {
    static const struct { int shoulder, forearm, hand; } arms[COOP_FEET] = {{RIGHT_SHOULDER, RIGHT_FOREARM, RIGHT_HAND}, {LEFT_SHOULDER, LEFT_FOREARM, LEFT_HAND}};
    const float hang[2][3] = {{0.12f, 0.0f, side == COOP_FOOT_RIGHT ? 0.12f : -0.12f}, {-0.2f, 0.0f, 0.0f}};
    const float *shoulder = skeleton->bones[arms[side].shoulder].keys[0].turn, *forearm = skeleton->bones[arms[side].forearm].keys[0].turn;
    float high = fmaxf(held_high(skeleton), ramp(-forearm[0], 0.9f, 1.5f)), with_weapon = side == COOP_FOOT_RIGHT && skeleton->armed ? 0.45f : 1.0f;
    float loose = sway->loose * 0.9f * (1.0f - high) * with_weapon * part, swing = (1.0f - 0.8f * high) * with_weapon * part;
    int axis;

    for (axis = 0; axis < 3; axis++) {
        turns[arms[side].shoulder][axis] += (hang[0][axis] - shoulder[axis]) * loose;
        turns[arms[side].forearm][axis] += (hang[1][axis] - forearm[axis]) * loose;
    }
    add(turns[arms[side].shoulder], sway->shoulder[side], swing);
    add(turns[arms[side].forearm], sway->forearm[side], swing);
    add(turns[arms[side].hand], sway->hand[side], swing);
}

/* Standing, the feet go where a weapon's motion has them; walking, the legs have their own to do */
static void step_with_swing(const CoopSwingPose *swing, const CoopFootHome homes[COOP_FEET], float grip, CoopGaitPose *gait) {
    static const struct { int ahead, lift; } feet[COOP_FEET] = {{COOP_RIGHT_FOOT_AHEAD, COOP_RIGHT_FOOT_LIFT}, {COOP_LEFT_FOOT_AHEAD, COOP_LEFT_FOOT_LIFT}};
    float part = (1.0f - gait->pace) * grip;
    int i;

    for (i = 0; i < COOP_FEET; i++) {
        const float *foot = &swing->at[feet[i].ahead]; /* ahead, left, yaw, heel */
        gait->ankle[i][2] -= foot[0] * part;
        gait->ankle[i][0] += foot[1] * part;
        gait->ankle[i][1] -= swing->at[feet[i].lift] * part;
        gait->foot_yaw[i] += foot[2] * part;
        if (foot[3] * part > 0.0f) {
            CoopGait_RollFoot(-homes[i].ankle[1], foot[3] * part, gait->foot_yaw[i], gait->ankle[i]);
            gait->foot_pitch[i] += foot[3] * part;
        }
    }
}

static void add_walk(const CoopSkeleton *skeleton, const CoopGaitPose *gait, const CoopSwayPose *sway, float grip, float busy,
                     float turns[COOP_POSE_BONES][3]) {
    static const int trunk[] = {HIPS, WAIST, CHEST, NECK, HEAD};
    float chest_back, neck_back; /* from where the hips point to where it looks, each its part of the way */
    size_t i;

    /* a stance is a fighter's, aslant and bent to a side: going somewhere, all of the trunk squares up */
    for (i = 0; i < sizeof(trunk) / sizeof(trunk[0]); i++) {
        const float *stance = skeleton->bones[trunk[i]].keys[0].turn;
        turns[trunk[i]][1] -= stance[1] * gait->upright * grip;
        turns[trunk[i]][2] -= stance[2] * gait->upright * grip;
    }
    turns[HIPS][1] += gait->hips_turn * grip;
    chest_back = -(CHEST_BACK + 0.25f * busy) * gait->hips_turn;
    neck_back = 0.45f * (-gait->hips_turn - chest_back);
    turns[CHEST][1] += chest_back * grip;
    turns[NECK][1] += neck_back * grip;
    turns[HEAD][1] += (-gait->hips_turn - chest_back - neck_back) * grip;
    add(turns[HIPS], sway->hips, grip);
    add_tipped(turns[CHEST], sway->waist, chest_back, grip);
    add_tipped(turns[CHEST], sway->chest, chest_back, grip * (1.0f - 0.6f * busy));
    add_tipped(turns[NECK], sway->neck, chest_back + neck_back, grip);
    add_arm(skeleton, sway, COOP_FOOT_RIGHT, grip * (1.0f - busy), turns);
    add_arm(skeleton, sway, COOP_FOOT_LEFT, grip * (1.0f - busy), turns);
}

/* The worn legs end and the worn body begins at the waist, which no stance of the game's bends: it would open a gap. The
   chest, a hand's breadth above, bends for both */
static void spare_waist(float turns[COOP_POSE_BONES][3]) {
    add(turns[CHEST], turns[WAIST], 1.0f);
    memset(turns[WAIST], 0, sizeof(turns[WAIST]));
}

void CoopMove_Matrices(const CoopMove *move, const CoopSkeleton *skeleton, float bones[COOP_POSE_BONES][16]) {
    float grip = 1.0f - ramp(fabsf(move->pitch), 0.1f, 0.9f); /* a figure falling over leaves the ground with its feet */
    float stance[COOP_POSE_BONES][16], turns[COOP_POSE_BONES][3], hips[3] = {0.0f, -move->lift, 0.0f};
    CoopFootHome homes[COOP_FEET];
    CoopGaitPose pose;
    CoopSwayPose sway;
    CoopTrunkWay way;
    const int swinging = has_swing(skeleton) && move->swing.at[COOP_WEIGHT] > 0.0f && grip > 0.0f;
    float drop;
    int i;

    memcpy(turns, move->turn, sizeof(turns));
    if (!move->gait.placed || !has_legs(skeleton)) {
        spare_waist(turns);
        chain(skeleton, (float)move->stance_frame, turns, hips, move->pitch, bones);
        return;
    }
    stance_chain(skeleton, stance);
    stance_feet(skeleton, homes);
    CoopGait_Pose(&move->gait, homes, &pose);
    CoopSway_Pose(&move->sway, &move->gait, &sway);
    step_with_swing(&move->swing, homes, grip, &pose);
    add_walk(skeleton, &pose, &sway, grip, move->busy, turns);
    hips[0] += sway.hips_aside * cosf(pose.hips_turn) * grip;
    hips[2] -= sway.hips_aside * sinf(pose.hips_turn) * grip;
    hips[1] += sway.hips_down * grip;
    spare_waist(turns);
    chain(skeleton, (float)move->stance_frame, turns, hips, move->pitch, bones);
    way = (CoopTrunkWay){move->look, grip, pose.pace, pose.upright};
    if (swinging) {
        CoopTrunk_Turn(&move->swing, &skeleton->swing.stance, &way, bones);
    }
    drop = drop_to_reach(move, &pose, bones) * grip;
    for (i = 0; i < COOP_POSE_BONES; i++) {
        bones[i][13] += drop;
    }
    for (i = 0; i < COOP_FEET && grip > 0.0f; i++) {
        place_leg(&legs[i], stance, &pose, i, grip, move->swing.at[COOP_HIPS_YAW] * (1.0f - pose.pace), bones);
    }
    if (has_swing(skeleton) && grip > 0.0f) { /* (after the legs, which a weapon keeps clear of) */
        const CoopArmsWay arms = {
            .look = move->look,
            .part = grip,
            .moving = fmaxf(pose.pace, move->busy),
            .left_free = fminf(fabsf(move->turn[LEFT_SHOULDER][0]) / CAST_RAISES, 1.0f),
            .shielded = skeleton->shielded,
            .handle = skeleton->handle,
        };
        CoopSwingPose held = move->swing;
        CoopSwing_Carry(&skeleton->swing, move->carried * (1.0f - held_high(skeleton)), &held);
        CoopArms_Place(&skeleton->swing, &held, &arms, stance, bones);
    }
}

int CoopSkeleton_Wield(CoopSkeleton *skeleton, const uint8_t *file, size_t size, int number, CoopHands hands, CoopSwingHit hit) {
    const int shoots = hands == COOP_HANDS_BOW || hands == COOP_HANDS_CROSSBOW;
    float stance[COOP_POSE_BONES][16];
    CoopWeaponFile weapon;
    CoopMotions motions;

    memset(&skeleton->swing, 0, sizeof(skeleton->swing));
    if (!CoopWeaponFile_Read(file, size, shoots ? 2 : 1, &weapon)) {
        return 0;
    }
    if (shoots) {
        hands = weapon.left_holds ? COOP_HANDS_BOW : COOP_HANDS_CROSSBOW;
    }
    motions = CoopMotions_Of(number, hands);
    skeleton->handle = shoots ? (CoopHandle){{0.0f, 0.0f}, 0.0f, 0.0f} : CoopHandle_Of(number);
    stance_chain(skeleton, stance);
    CoopSwing_Make(&skeleton->swing, &motions, hands, hit, &weapon, stance);
    return 1;
}

void CoopSkeleton_Outline(CoopSkeleton *skeleton, const CoopOutline *right_holds, const CoopOutline *left_holds) {
    skeleton->swing.right_holds = *right_holds;
    skeleton->swing.left_holds = *left_holds;
}
