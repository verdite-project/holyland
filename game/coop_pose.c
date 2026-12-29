/* coop_pose.c: PC-only. (game/coop_pose.h) The file's layout is RelocFile's, RelocEntry's and PoolNodeKey's (core/game.h). */
#include <math.h>
#include <string.h>

#include "coop_pose.h"

#define FILE_HEAD 0x10u
#define NODE_BYTES 0x40u
#define KEY_BYTES 0x80u
#define PI 3.14159265f
#define ANGLE_MOST 100.0f  /* a stance's angles and places are far below these; more is a broken file */
#define PLACE_MOST 10000.0f
#define EASE_SECONDS 0.07f

/* the bones by what they are: legs hang from the hips, the rest from the spine (the figure faces -z; `right` is the side that holds the weapon) */
enum { HIPS = 0, RIGHT_THIGH = 1, RIGHT_SHIN, RIGHT_FOOT, LEFT_THIGH, LEFT_SHIN, LEFT_FOOT, WAIST, CHEST, NECK, HEAD,
       RIGHT_SHOULDER, RIGHT_ARM, RIGHT_FOREARM, RIGHT_HAND, RIGHT_HELD, LEFT_SHOULDER, LEFT_ARM, LEFT_FOREARM, LEFT_HAND, LEFT_HELD };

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

/* a stride: how far the thighs swing, how much the shins bend and the arms swing with them (forwards is a negative x turn) */
static void stride(CoopMove *to, float phase, float swing, float bend, float arms) {
    float right = sinf(phase), left = -right;

    to->turn[RIGHT_THIGH][0] = -swing * right;
    to->turn[LEFT_THIGH][0] = -swing * left;
    to->turn[RIGHT_SHIN][0] = bend * (0.25f + 0.75f * fmaxf(0.0f, cosf(phase)));
    to->turn[LEFT_SHIN][0] = bend * (0.25f + 0.75f * fmaxf(0.0f, -cosf(phase)));
    to->turn[RIGHT_SHOULDER][0] = arms * right;
    to->turn[LEFT_SHOULDER][0] = arms * left;
    to->turn[CHEST][1] = 0.12f * arms * right;
    to->lift = -2.0f * fabsf(swing) * (1.0f - fabsf(right));
}

static void side_step(CoopMove *to, float phase, float way) {
    float open = sinf(phase);

    to->turn[RIGHT_THIGH][2] = way * 0.22f * open;
    to->turn[LEFT_THIGH][2] = -way * 0.22f * open;
    to->turn[RIGHT_SHIN][0] = 0.25f * fmaxf(0.0f, cosf(phase));
    to->turn[LEFT_SHIN][0] = 0.25f * fmaxf(0.0f, -cosf(phase));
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
    to->turn[RIGHT_THIGH][0] = 0.15f * down;
    to->turn[LEFT_THIGH][0] = -0.35f * down;
    to->turn[LEFT_SHIN][0] = 0.3f * down;
}

static void cast(CoopMove *to, float t) {
    float out = ramp(t, 0.0f, 0.2f) * (1.0f - ramp(t, 0.5f, 0.8f));

    to->turn[LEFT_SHOULDER][0] = -1.6f * out;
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

static float act_seconds(uint8_t act) {
    switch (act) {
    case COOP_ACT_ATTACK: return 0.65f;
    case COOP_ACT_CAST: return 0.8f;
    case COOP_ACT_HURT: return 0.45f;
    default: return 0.0f; /* until another begins */
    }
}

static void act_target(const CoopMove *move, float t, CoopMove *to) {
    memset(to, 0, sizeof(*to));
    switch (move->act) {
    case COOP_ACT_WALK: stride(to, 2.0f * PI * t / 1.0f, 0.42f, 0.55f, 0.3f); break;
    case COOP_ACT_RUN:
        stride(to, 2.0f * PI * t / 0.66f, 0.75f, 1.1f, 0.6f);
        to->turn[WAIST][0] = 0.14f;
        break;
    case COOP_ACT_BACK: stride(to, -2.0f * PI * t / 1.0f, 0.34f, 0.45f, 0.2f); break;
    case COOP_ACT_LEFT: side_step(to, 2.0f * PI * t / 0.8f, -1.0f); break;
    case COOP_ACT_RIGHT: side_step(to, 2.0f * PI * t / 0.8f, 1.0f); break;
    case COOP_ACT_ATTACK: swing(to, t); break;
    case COOP_ACT_CAST: cast(to, t); break;
    case COOP_ACT_HURT: flinch(to, t); break;
    case COOP_ACT_DOWN: fall(to, t); break;
    default: break;
    }
}

void CoopMove_Begin(CoopMove *move, uint8_t act) {
    int strides = (move->act == COOP_ACT_WALK && act == COOP_ACT_RUN) || (move->act == COOP_ACT_RUN && act == COOP_ACT_WALK);

    move->act = act < COOP_ACT_COUNT ? act : COOP_ACT_STAND;
    if (!strides) {
        move->act_frame = 0;
    }
}

void CoopMove_Step(CoopMove *move, const CoopSkeleton *skeleton, float frames_a_second) {
    float t = (float)move->act_frame / frames_a_second, most = act_seconds(move->act);
    float ease = 1.0f - expf(-1.0f / (EASE_SECONDS * frames_a_second));
    CoopMove to;
    int i, axis;

    if (most > 0.0f && t >= most) {
        CoopMove_Begin(move, COOP_ACT_STAND);
        t = 0.0f;
    }
    act_target(move, t, &to);
    for (i = 0; i < COOP_POSE_BONES; i++) {
        for (axis = 0; axis < 3; axis++) {
            move->turn[i][axis] += (to.turn[i][axis] - move->turn[i][axis]) * ease;
        }
    }
    move->lift += (to.lift - move->lift) * ease;
    move->pitch += (to.pitch - move->pitch) * ease;
    move->act_frame++;
    move->stance_frame = skeleton->frames > 1 ? (move->stance_frame + 1) % (skeleton->frames - 1) : 0;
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

void CoopMove_Matrices(const CoopMove *move, const CoopSkeleton *skeleton, float bones[COOP_POSE_BONES][16]) {
    const float tip_turn[3] = {move->pitch, 0.0f, 0.0f}, nowhere[3] = {0.0f, 0.0f, 0.0f};
    float tip[16];
    int i, axis;

    place_matrix(tip_turn, nowhere, tip);
    for (i = 0; i < COOP_POSE_BONES; i++) {
        int bone = skeleton->order[i], parent = skeleton->bones[bone].parent;
        float place[3], turn[3], local[16];

        stance_bone(skeleton, bone, (float)move->stance_frame, place, turn);
        for (axis = 0; axis < 3; axis++) {
            turn[axis] += move->turn[bone][axis];
        }
        place_matrix(turn, place, local);
        if (parent >= 0) {
            multiply(bones[parent], local, bones[bone]);
            continue;
        }
        /* the hips: what tips the figure over turns it about them, and they come down with it */
        local[12] = local[13] = local[14] = 0.0f;
        multiply(tip, local, bones[bone]);
        bones[bone][12] = place[0];
        bones[bone][13] = place[1] * cosf(move->pitch) - move->lift;
        bones[bone][14] = place[2];
    }
}
