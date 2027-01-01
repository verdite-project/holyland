/* coop_swing.c: PC-only. (game/coop_swing.h) The file is a PlayerArmFile (player/player.h) with a ModelFile and a
   MotionFile (model/model.h) in it. */
#include <math.h>
#include <string.h>

#include "coop_swing.h"

#define PI 3.14159265f
#define DEGREE (PI / 180.0f)
#define FILE_MOST 0x100000u
#define MOTIONS_AT 0x10u
#define MOTION_ENTRY 0x10u
#define MOTION_HEAD 0x10u
#define PART_BYTES 0x10u
#define KEY_BYTES 0x12u
#define VECTOR_BYTES 12u
#define PARTS_MOST 24u
#define KEYS_MOST 64u
#define NUMBER_MOST 10000.0f /* the disc's are below 200; more is a broken file */
#define ANCHOR_BYTES 0x10u
#define TRAIL_POINTS 2u
#define ARM_LENGTH 59.5f     /* of the motions' arms, shoulder to wrist */
#define BIGGER 1.4f          /* their units are the world's, in which the figure is drawn this much bigger */
#define SWING_LOOKS 0.7f
#define RISE_MOST 14.0f      /* frames from the stance into the motion, at most */
#define RECOVER_FRAMES 12.0f /* from the motion's end back to the stance */
#define LOOSE_RECOVER_FRAMES 16.0f

/* ---- Reading ---------------------------------------------------------------------------------------- */

typedef struct {
    const uint8_t *at;
    size_t size;
} Bytes;

static uint32_t get32(const uint8_t *at) {
    uint32_t v;
    memcpy(&v, at, 4);
    return v;
}

static uint16_t get16(const uint8_t *at) {
    uint16_t v;
    memcpy(&v, at, 2);
    return v;
}

/* a part of a file; none when it is not all in it */
static Bytes within(Bytes file, size_t from, size_t size) {
    if (from > file.size || file.size - from < size) {
        return (Bytes){NULL, 0};
    }
    return (Bytes){file.at + from, size};
}

typedef struct {
    Bytes file;           /* the motion, from its MotionData on */
    uint32_t vectors, vector_count;
    uint32_t last_frame;
    uint32_t part_count;
    int parent[PARTS_MOST];
    uint8_t order[PARTS_MOST], ordered; /* a parent before its children */
} Motion;

/* the bones of a motion by what they are */
typedef struct {
    int chest, shoulder[COOP_ARMS], elbow[COOP_ARMS], wrist[COOP_ARMS], held[COOP_ARMS]; /* held: -1, nothing */
} ArmBones;

static const uint8_t *part_at(const Motion *motion, uint32_t part) {
    return motion->file.at + MOTION_HEAD + part * PART_BYTES;
}

static int order_parts(Motion *motion) {
    struct { uint32_t part; int parent; } waiting[2 * PARTS_MOST + 1];
    uint32_t left = 0;
    uint8_t met[PARTS_MOST] = {0};

    waiting[left].part = 0;
    waiting[left++].parent = -1;
    while (left > 0) {
        uint32_t part = waiting[--left].part;
        int parent = waiting[left].parent;
        uint32_t child, sibling;

        if (part >= motion->part_count || met[part]) {
            return 0;
        }
        met[part] = 1;
        motion->parent[part] = parent;
        motion->order[motion->ordered++] = (uint8_t)part;
        child = part_at(motion, part)[3];
        sibling = part_at(motion, part)[4];
        if (sibling != 0) {
            waiting[left].part = sibling;
            waiting[left++].parent = parent;
        }
        if (child != 0) {
            waiting[left].part = child;
            waiting[left++].parent = (int)part;
        }
    }
    return 1;
}

static int keys_valid(const Motion *motion, uint32_t part) {
    const uint8_t *record = part_at(motion, part);
    uint32_t count = record[0], i, j;
    Bytes keys = within(motion->file, get32(record + 8), count * KEY_BYTES);

    if (count == 0 || count > KEYS_MOST || get32(record + 8) == 0 || keys.at == NULL) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        for (j = 4; j < KEY_BYTES; j += 2) {
            if (get16(keys.at + i * KEY_BYTES + j) >= motion->vector_count) {
                return 0;
            }
        }
    }
    return 1;
}

static int read_motion(Bytes file, Motion *motion) {
    uint32_t i, size;
    Bytes head = within(file, 0, MOTION_HEAD);

    memset(motion, 0, sizeof(*motion));
    if (head.at == NULL) {
        return 0;
    }
    size = get32(head.at);
    motion->file = within(file, 0, size);
    motion->vectors = get32(head.at + 4);
    motion->last_frame = get16(head.at + 12);
    motion->part_count = head.at[14];
    if (motion->file.at == NULL || motion->last_frame == 0 || motion->last_frame >= COOP_SWING_FRAMES || motion->part_count > PARTS_MOST ||
        within(motion->file, MOTION_HEAD, motion->part_count * PART_BYTES).at == NULL || motion->vectors > size) {
        return 0;
    }
    motion->vector_count = (size - motion->vectors) / VECTOR_BYTES;
    if (!order_parts(motion)) {
        return 0;
    }
    for (i = 0; i < motion->ordered; i++) {
        if (!keys_valid(motion, motion->order[i])) {
            return 0;
        }
    }
    return 1;
}

static int child_of(const Motion *motion, int part) {
    return part >= 0 ? part_at(motion, (uint32_t)part)[3] - (part_at(motion, (uint32_t)part)[3] == 0) : -1;
}

static int find_bones(const Motion *motion, ArmBones *bones) {
    int side;

    bones->chest = 0;
    bones->shoulder[COOP_ARM_RIGHT] = child_of(motion, 0);
    if (bones->shoulder[COOP_ARM_RIGHT] < 0) {
        return 0;
    }
    bones->shoulder[COOP_ARM_LEFT] = part_at(motion, (uint32_t)bones->shoulder[COOP_ARM_RIGHT])[4];
    if (bones->shoulder[COOP_ARM_LEFT] == 0) {
        return 0;
    }
    for (side = 0; side < COOP_ARMS; side++) {
        bones->elbow[side] = child_of(motion, bones->shoulder[side]);
        bones->wrist[side] = child_of(motion, bones->elbow[side]);
        bones->held[side] = child_of(motion, bones->wrist[side]);
        if (bones->wrist[side] < 0) {
            return 0;
        }
    }
    return bones->held[COOP_ARM_RIGHT] >= 0;
}

/* ---- A frame of it, as ModelMotion_Step has it ------------------------------------------------------ */

static void vector(const Motion *motion, uint32_t index, float out[3]) {
    memcpy(out, motion->file.at + motion->vectors + index * VECTOR_BYTES, VECTOR_BYTES);
}

static float hermite(float a, float b, float out_a, float in_b, float t) {
    float t2 = t * t, t3 = t2 * t;
    return a * (2.0f * t3 - 3.0f * t2 + 1.0f) + b * (3.0f * t2 - 2.0f * t3) + out_a * (t3 - 2.0f * t2 + t) + in_b * (t3 - t2);
}

/* a key's vectors begin at `from` (MotionKey: itself, the way in, the way out) */
static int curve(const Motion *motion, const uint8_t *key, const uint8_t *next, uint32_t from, float t, float out[3]) {
    float a[3], b[3], leaving[3], arriving[3];
    int i;

    vector(motion, get16(key + from), a);
    vector(motion, get16(next + from), b);
    vector(motion, get16(key + from + 4), leaving);
    vector(motion, get16(next + from + 2), arriving);
    for (i = 0; i < 3; i++) {
        out[i] = hermite(a[i], b[i], leaving[i], arriving[i], t);
        if (!(fabsf(out[i]) < NUMBER_MOST)) { /* (a NaN too) */
            return 0;
        }
    }
    return 1;
}

static int local_bone(const Motion *motion, uint32_t part, uint32_t frame, CoopTurn *turn, float place[3]) {
    static const float x[3] = {1.0f, 0.0f, 0.0f}, y[3] = {0.0f, 1.0f, 0.0f}, z[3] = {0.0f, 0.0f, 1.0f};
    const uint8_t *record = part_at(motion, part), *key = motion->file.at + get32(record + 8), *next;
    uint32_t count = record[0], i = 0;
    float angles[3], t = 0.0f;

    while (i + 1 < count && frame >= get16(key + KEY_BYTES)) {
        i++;
        key += KEY_BYTES;
    }
    next = i + 1 < count ? key + KEY_BYTES : key;
    if (next != key && get16(key + 2) != 0) {
        t = fminf(fmaxf(((float)frame - (float)get16(key)) / (float)get16(key + 2), 0.0f), 1.0f);
    }
    if (!curve(motion, key, next, 4, t, place) || !curve(motion, key, next, 10, t, angles)) {
        return 0;
    }
    *turn = CoopTurn_Then(CoopTurn_Then(CoopTurn_About(x, angles[0]), CoopTurn_About(z, angles[2])), CoopTurn_About(y, angles[1]));
    return 1;
}

typedef struct {
    CoopTurn turn[PARTS_MOST];
    float place[PARTS_MOST][3];
} Posed;

static int pose_parts(const Motion *motion, uint32_t frame, Posed *posed) {
    uint32_t i;
    int axis;

    for (i = 0; i < motion->ordered; i++) {
        uint32_t part = motion->order[i];
        int parent = motion->parent[part];

        if (!local_bone(motion, part, frame, &posed->turn[part], posed->place[part])) {
            return 0;
        }
        if (parent >= 0) {
            CoopTurn_Apply(posed->turn[parent], posed->place[part], posed->place[part]);
            for (axis = 0; axis < 3; axis++) {
                posed->place[part][axis] += posed->place[parent][axis];
            }
            posed->turn[part] = CoopTurn_Then(posed->turn[part], posed->turn[parent]);
        }
    }
    return 1;
}

static void sample(const Posed *posed, const ArmBones *bones, CoopSwingFrame *frame) {
    static const float palm[COOP_ARMS][3] = {{2.1f, 14.85f, 0.0f}, {-2.1f, 14.85f, 0.0f}}; /* in the hand */
    const float *right = posed->place[bones->shoulder[COOP_ARM_RIGHT]], *left = posed->place[bones->shoulder[COOP_ARM_LEFT]];
    int held = bones->held[COOP_ARM_RIGHT], side, axis;
    CoopTurn back = CoopTurn_Back(posed->turn[held]);
    const float ahead[3] = {0.0f, 0.0f, -1.0f};
    float way[3];

    for (side = 0; side < COOP_ARMS; side++) {
        CoopArmTurns *arm = &frame->arms[side];
        float at[3];

        arm->upper = posed->turn[bones->shoulder[side]];
        arm->forearm = posed->turn[bones->elbow[side]];
        arm->hand = posed->turn[bones->wrist[side]];
        arm->held = bones->held[side] >= 0 ? posed->turn[bones->held[side]] : arm->hand;
        CoopTurn_Apply(arm->hand, palm[side], at);
        for (axis = 0; axis < 3; axis++) {
            at[axis] += posed->place[bones->wrist[side]][axis] - posed->place[held][axis];
        }
        CoopTurn_Apply(back, at, frame->palms[side]);
    }
    for (axis = 0; axis < 3; axis++) {
        frame->chest[axis] = 0.5f * (right[axis] + left[axis]);
        frame->right_wrist[axis] = (posed->place[bones->wrist[COOP_ARM_RIGHT]][axis] - right[axis]) / ARM_LENGTH;
    }
    CoopTurn_Apply(posed->turn[bones->chest], ahead, way);
    frame->chest_yaw = atan2f(-way[0], -way[2]);
}

static int sample_motion(Bytes file, CoopSwingMotion *to, uint32_t *size, int *left_holds) {
    Motion motion;
    ArmBones bones;
    uint32_t frame;

    if (!read_motion(file, &motion) || !find_bones(&motion, &bones)) {
        return 0;
    }
    for (frame = 0; frame <= motion.last_frame; frame++) {
        Posed posed;
        CoopSwingFrame *at = &to->at[frame];

        if (!pose_parts(&motion, frame, &posed)) {
            return 0;
        }
        sample(&posed, &bones, at);
        if (frame > 0) { /* (past half a turn it goes on counting) */
            at->chest_yaw = at[-1].chest_yaw + remainderf(at->chest_yaw - at[-1].chest_yaw, 2.0f * PI);
        }
    }
    to->frames = motion.last_frame + 1;
    *size = (uint32_t)motion.file.size;
    *left_holds = bones.held[COOP_ARM_LEFT] >= 0;
    return 1;
}

/* the further end of the line the motion's trail is drawn from (WeaponTrail_Update): on most the second point, on some the first */
static void read_tip(Bytes model, float tip[3]) {
    uint32_t i;

    memset(tip, 0, 3 * sizeof(float));
    for (i = 0; i < TRAIL_POINTS; i++) {
        Bytes anchor = within(model, 0x10 + i * ANCHOR_BYTES, ANCHOR_BYTES);
        float at[3];

        if (anchor.at == NULL) {
            return;
        }
        memcpy(at, anchor.at, sizeof(at));
        if (fabsf(at[0]) < 400.0f && fabsf(at[1]) < 400.0f && fabsf(at[2]) < 400.0f && at[2] < tip[2]) { /* (not a NaN) */
            memcpy(tip, at, sizeof(at));
        }
    }
}

/* ---- The body under the arms ------------------------------------------------------------------------- */

static float ramp(float t, float from, float to) {
    float x = (t - from) / (to - from);
    x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    return x * x * x * (x * (6.0f * x - 15.0f) + 10.0f);
}

/* nearly v while it is small, and never past most */
static float soft(float v, float most) {
    return most * tanhf(v / most);
}

/* a curve over a motion's frames, held at its ends */
static float curve_at(const float curve_[COOP_SWING_FRAMES], uint32_t frames, float frame) {
    float at = fminf(fmaxf(frame, 0.0f), (float)(frames - 1));
    uint32_t i = (uint32_t)at, next = i + 1 < frames ? i + 1 : i;

    return curve_[i] + (curve_[next] - curve_[i]) * (at - (float)i);
}

static void smooth(float curve_[COOP_SWING_FRAMES], uint32_t frames) {
    static const float parts[] = {0.06f, 0.24f, 0.4f, 0.24f, 0.06f};
    float from[COOP_SWING_FRAMES];
    uint32_t i;
    int j;

    memcpy(from, curve_, sizeof(from));
    for (i = 0; i < frames; i++) {
        curve_[i] = 0.0f;
        for (j = -2; j <= 2; j++) {
            curve_[i] += parts[j + 2] * curve_at(from, frames, (float)i + (float)j);
        }
    }
}

/* Where the chest turns to. The motions for two hands turn it themselves, some further than a standing man can; those for
   one leave it still, where a man's would go with his arm: back with it, and round behind the blow */
static void chest_yaws(const CoopSwing *swing, const CoopSwingMotion *motion, float yaws[COOP_SWING_FRAMES]) {
    float least = 0.0f, most = 0.0f;
    uint32_t i;
    int still;

    for (i = 0; i < motion->frames; i++) {
        least = fminf(least, motion->at[i].chest_yaw);
        most = fmaxf(most, motion->at[i].chest_yaw);
    }
    still = swing->grip == COOP_GRIP_ONE_HAND && most - least < 0.35f;
    for (i = 0; i < motion->frames; i++) {
        const CoopSwingFrame *at = &motion->at[i];
        yaws[i] = still ? soft(0.62f * (at->right_wrist[2] + 0.3f) - 0.42f * at->right_wrist[0], 0.8f) : soft(at->chest_yaw, 72.0f * DEGREE);
    }
    smooth(yaws, motion->frames);
}

/* 0 to 1 as it comes to where it strikes, and back */
static float striking(const CoopSwing *swing, float t) {
    return ramp(t, swing->hit.from - 8.0f, swing->hit.from - 1.0f) * (1.0f - ramp(t, swing->hit.to + 1.0f, swing->hit.to + 9.0f));
}

/* A motion's arms were made for a chest that turned further: they come round with the figure's, but not as it strikes, when
   they must go where the player's do */
static void bring_arms_round(const CoopSwing *swing, CoopSwingMotion *motion, const float yaws[COOP_SWING_FRAMES]) {
    static const float up[3] = {0.0f, 1.0f, 0.0f};
    uint32_t i;
    int side;

    for (i = 0; i < motion->frames; i++) {
        CoopSwingFrame *at = &motion->at[i];
        float more = (yaws[i] - at->chest_yaw) * (1.0f - striking(swing, (float)i));
        CoopTurn round = CoopTurn_About(up, more);

        if (fabsf(at->chest_yaw) < 0.3f) {
            continue;
        }
        for (side = 0; side < COOP_ARMS; side++) {
            CoopArmTurns *arm = &at->arms[side];
            arm->upper = CoopTurn_Then(arm->upper, round);
            arm->forearm = CoopTurn_Then(arm->forearm, round);
            arm->hand = CoopTurn_Then(arm->hand, round);
            arm->held = CoopTurn_Then(arm->held, round);
        }
    }
}

/* 1 when the point leads through the strike */
static float thrust_of(const CoopSwing *swing) {
    static const float point[3] = {0.0f, 0.0f, -1.0f};
    const CoopSwingMotion *motion = &swing->motions[0];
    float least = 1.0f;
    uint32_t i;

    for (i = (uint32_t)(0.35f * swing->hit.from); i <= (uint32_t)swing->hit.from && i < motion->frames; i++) {
        float way[3];
        CoopTurn_Apply(motion->at[i].arms[COOP_ARM_RIGHT].held, point, way);
        least = fminf(least, -way[2]);
    }
    return ramp(least, 0.6f, 0.9f);
}

static void strike_body(const CoopSwing *swing, uint32_t frames, float t, CoopSwingBody *body) {
    const float from = swing->hit.from, to = swing->hit.to, end = (float)frames - 1.0f;
    float two = swing->grip == COOP_GRIP_TWO_HANDS ? 1.0f : 0.0f, lunge = 1.0f + 0.9f * swing->thrust;
    float back = ramp(t, 0.0f, 0.6f * from) * (1.0f - ramp(t, 0.6f * from, from - 1.0f));
    float into = ramp(t, from - 6.0f, from + 1.0f) * (1.0f - ramp(t, to + 2.0f, end + 5.0f));
    float out = ramp(t, from - 8.0f, from - 1.0f), home = ramp(t, end - 3.0f, end + 7.0f);

    body->pitch += -0.07f * (1.0f + 0.4f * two) * back + (0.14f + 0.08f * two + 0.06f * swing->thrust) * into;
    body->hips_ahead += -4.5f * back + 10.0f * lunge * into;
    body->hips_down += 1.5f * back + (3.5f + 2.0f * two + 3.0f * swing->thrust) * into;
    body->step = (13.0f + 4.0f * two) * lunge * out * (1.0f - home);
    body->step_height = (4.0f + 1.5f * two) * 4.0f * (out * (1.0f - out) + 0.7f * home * (1.0f - home));
    body->heel = into;
    body->off_arm = into - 0.35f * back;
}

/* As the motion moves its shoulders, the trunk leans and the knees bend */
static void lean_with_chest(const CoopSwingMotion *motion, uint32_t i, float mean_z, CoopSwingBody *body) {
    const float *chest = motion->at[i].chest;

    body->pitch = soft(0.55f * (mean_z - chest[2]) / BIGGER / 50.0f, 0.14f);
    body->hips_down = soft(0.3f * fmaxf(0.0f, chest[1] - motion->at[0].chest[1]) / BIGGER, 5.0f);
}

static void work_out_body(const CoopSwing *swing, CoopSwingMotion *motion, CoopSwingPart part) {
    float yaws[COOP_SWING_FRAMES], mean_z = 0.0f;
    uint32_t i;

    chest_yaws(swing, motion, yaws);
    if (part == COOP_SWING_STRIKE) {
        bring_arms_round(swing, motion, yaws);
    }
    for (i = 0; i < motion->frames; i++) {
        mean_z += motion->at[i].chest[2] / (float)motion->frames;
    }
    for (i = 0; i < motion->frames; i++) {
        CoopSwingBody *body = &motion->at[i].body;
        float t = (float)i, hips = curve_at(yaws, motion->frames, t + 2.5f), chest = curve_at(yaws, motion->frames, t + 1.0f);

        memset(body, 0, sizeof(*body));
        body->chest_yaw = chest;
        body->hips_yaw = 0.45f * hips;
        if (part == COOP_SWING_STRIKE) {
            lean_with_chest(motion, i, mean_z, body);
            body->roll = 0.1f * (chest - hips);
            strike_body(swing, motion->frames, t, body);
            body->looks = SWING_LOOKS * striking(swing, t);
        } else {
            body->pitch = part == COOP_SWING_AIM ? -0.03f * ramp(t, 8.0f, 26.0f) : -0.03f;
            body->hips_down = 1.5f;
            body->looks = 1.0f;
        }
    }
}

int CoopSwing_Read(const uint8_t *data, size_t size, CoopGrip grip, CoopSwingHit hit, CoopSwing *swing) {
    const Bytes file = {data, size};
    uint32_t wanted = grip == COOP_GRIP_BOW ? 2 : 1, i, at;
    Bytes motions;

    memset(swing, 0, sizeof(*swing));
    swing->grip = grip;
    if (data == NULL || size < 0x20 || size > FILE_MOST || get32(data + 8) == 0) {
        return 0;
    }
    motions = get32(data + 0x1C) < size ? within(file, get32(data + 0x1C), size - get32(data + 0x1C)) : (Bytes){NULL, 0};
    if (motions.at == NULL || motions.size < MOTIONS_AT || get32(motions.at + 4) < wanted || get32(motions.at + 4) > 32) {
        return 0;
    }
    at = MOTIONS_AT + get32(motions.at + 4) * MOTION_ENTRY;
    for (i = 0; i < wanted; i++) {
        uint32_t whole = 0;
        int left_holds = 0;

        if (at > motions.size || !sample_motion(within(motions, at, motions.size - at), &swing->motions[i], &whole, &left_holds)) {
            swing->motions[0].frames = swing->motions[1].frames = 0;
            return 0;
        }
        if (grip == COOP_GRIP_BOW && !left_holds) {
            swing->grip = COOP_GRIP_CROSSBOW;
        }
        at += whole;
    }
    swing->hit.from = fminf(fmaxf(hit.from, 6.0f), (float)swing->motions[0].frames);
    swing->hit.to = fmaxf(hit.to, swing->hit.from);
    if (grip == COOP_GRIP_BOW) {
        work_out_body(swing, &swing->motions[0], COOP_SWING_AIM);
        work_out_body(swing, &swing->motions[1], COOP_SWING_LOOSE);
        return 1;
    }
    read_tip(get32(data + 0x18) < size ? within(file, get32(data + 0x18), size - get32(data + 0x18)) : (Bytes){NULL, 0}, swing->tip);
    swing->thrust = thrust_of(swing);
    work_out_body(swing, &swing->motions[0], COOP_SWING_STRIKE);
    return 1;
}

/* ---- At a moment ------------------------------------------------------------------------------------- */

static float mix(float a, float b, float part) {
    return a + (b - a) * part;
}

/* a bone's turn on the one above it, between two */
static CoopTurn joint_between(CoopTurn a, CoopTurn a_above, CoopTurn b, CoopTurn b_above, float part, CoopTurn above) {
    return CoopTurn_Then(CoopTurn_Between(CoopTurn_Then(a, CoopTurn_Back(a_above)), CoopTurn_Then(b, CoopTurn_Back(b_above)), part), above);
}

/* the arm below a shoulder turned to `upper` */
static CoopArmTurns below(const CoopArmTurns *a, const CoopArmTurns *b, float part, CoopTurn upper) {
    CoopArmTurns out;

    out.upper = upper;
    out.forearm = joint_between(a->forearm, a->upper, b->forearm, b->upper, part, out.upper);
    out.hand = joint_between(a->hand, a->forearm, b->hand, b->forearm, part, out.forearm);
    out.held = joint_between(a->held, a->hand, b->held, b->hand, part, out.hand);
    return out;
}

CoopArmTurns CoopArmTurns_Between(const CoopArmTurns *a, const CoopArmTurns *b, float part) {
    return below(a, b, part, CoopTurn_Between(a->upper, b->upper, part));
}

/* Takes the way `from` to `to` by way of `middle`: one turn for each `to`, without a jump anywhere but right opposite `middle` */
static CoopTurn by_way_of(const float from[3], const float middle[3], const float to[3]) {
    return CoopTurn_Then(CoopTurn_FromTo(from, middle), CoopTurn_FromTo(middle, to));
}

static int make_unit(float v[3]) {
    float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    int i;

    for (i = 0; i < 3 && length > 1.0e-4f; i++) {
        v[i] /= length;
    }
    return length > 1.0e-4f;
}

/* The upper arm goes along a curve which is the more drawn to the front and its own side the further up it goes, and turns about its own length
   evenly on the way. (The shortest turn would go over the head by the front or by the back as a degree more or less has it) */
CoopArmTurns CoopArmTurns_Raise(int side, const CoopArmTurns *a, const CoopArmTurns *b, float part) {
    static const float along[3] = {0.0f, 1.0f, 0.0f};
    const float open[3] = {side == COOP_ARM_RIGHT ? -0.6f : 0.6f, 0.0f, -0.8f};
    float from[3], to[3], middle[3], now[3], cosine, drawn, twist;
    CoopTurn about;
    int i;

    CoopTurn_Apply(a->upper, along, from);
    CoopTurn_Apply(b->upper, along, to);
    cosine = from[0] * to[0] + from[1] * to[1] + from[2] * to[2];
    drawn = ramp(-cosine, -0.5f, 0.7f);
    for (i = 0; i < 3; i++) {
        middle[i] = 0.5f * (from[i] + to[i]) + drawn * open[i];
        now[i] = (1.0f - part) * (1.0f - part) * from[i] + 2.0f * part * (1.0f - part) * middle[i] + part * part * to[i];
    }
    if (!make_unit(middle) || !make_unit(now)) {
        return CoopArmTurns_Between(a, b, part);
    }
    about = CoopTurn_Then(CoopTurn_Back(a->upper), CoopTurn_Then(b->upper, CoopTurn_Back(by_way_of(from, middle, to))));
    twist = 2.0f * atan2f(about.x * from[0] + about.y * from[1] + about.z * from[2], about.w);
    twist -= 2.0f * PI * roundf(twist / (2.0f * PI));
    return below(a, b, part, CoopTurn_Then(CoopTurn_Then(a->upper, CoopTurn_About(from, twist * part)), by_way_of(from, middle, now)));
}

static void blend_arms(const CoopArmTurns a[COOP_ARMS], const float a_palms[COOP_ARMS][3], const CoopArmTurns b[COOP_ARMS],
                       const float b_palms[COOP_ARMS][3], float part, CoopSwingPose *out) {
    int side, axis;

    for (side = 0; side < COOP_ARMS; side++) {
        out->arms[side] = CoopArmTurns_Between(&a[side], &b[side], part);
        for (axis = 0; axis < 3; axis++) {
            out->palms[side][axis] = mix(a_palms[side][axis], b_palms[side][axis], part);
        }
    }
}

static CoopSwingBody blend_body(const CoopSwingBody *a, const CoopSwingBody *b, float a_part, float b_part) {
    return (CoopSwingBody){
        .hips_yaw = a->hips_yaw * a_part + b->hips_yaw * b_part,
        .chest_yaw = a->chest_yaw * a_part + b->chest_yaw * b_part,
        .pitch = a->pitch * a_part + b->pitch * b_part,
        .roll = a->roll * a_part + b->roll * b_part,
        .hips_ahead = a->hips_ahead * a_part + b->hips_ahead * b_part,
        .hips_down = a->hips_down * a_part + b->hips_down * b_part,
        .step = a->step * a_part + b->step * b_part,
        .step_height = a->step_height * a_part + b->step_height * b_part,
        .heel = a->heel * a_part + b->heel * b_part,
        .looks = a->looks * a_part + b->looks * b_part,
        .off_arm = a->off_arm * a_part + b->off_arm * b_part,
    };
}

static const CoopSwingMotion *motion_of(const CoopSwing *swing, CoopSwingPart part) {
    return &swing->motions[part == COOP_SWING_LOOSE ? 1 : 0];
}

float CoopSwing_Length(const CoopSwing *swing, CoopSwingPart part) {
    float end = (float)motion_of(swing, part)->frames - 1.0f;

    switch (part) {
    case COOP_SWING_STRIKE: return end + RECOVER_FRAMES;
    case COOP_SWING_LOOSE: return end + LOOSE_RECOVER_FRAMES;
    default: return INFINITY;
    }
}

static float weight_at(const CoopSwing *swing, CoopSwingPart part, float frame) {
    float end = (float)motion_of(swing, part)->frames - 1.0f;

    switch (part) {
    case COOP_SWING_STRIKE: return ramp(frame, -1.0f, fminf(0.78f * swing->hit.from, RISE_MOST)) * (1.0f - ramp(frame, end - 4.0f, end + RECOVER_FRAMES));
    case COOP_SWING_AIM: return ramp(frame, -1.0f, 12.0f);
    default: return 1.0f - ramp(frame, 5.0f, end + LOOSE_RECOVER_FRAMES);
    }
}

void CoopSwing_Pose(const CoopSwing *swing, CoopSwingPart part, float frame, CoopSwingPose *pose) {
    const CoopSwingMotion *motion = motion_of(swing, part);
    float at = fminf(fmaxf(frame, 0.0f), (float)motion->frames - 1.0f);
    uint32_t i = (uint32_t)at;
    const CoopSwingFrame *a = &motion->at[i], *b = &motion->at[i + 1 < motion->frames ? i + 1 : i];

    memset(pose, 0, sizeof(*pose));
    pose->weight = weight_at(swing, part, frame);
    blend_arms(a->arms, a->palms, b->arms, b->palms, at - (float)i, pose);
    pose->body = blend_body(&a->body, &b->body, (1.0f - at + (float)i) * pose->weight, (at - (float)i) * pose->weight);
    pose->arrow = part != COOP_SWING_LOOSE || frame > (float)motion->frames + 4.0f ? 1.0f : 0.0f;
}

void CoopSwing_Blend(const CoopSwingPose *from, float from_part, const CoopSwingPose *to, float to_part, CoopSwingPose *out) {
    CoopSwingPose made;
    float a = from->weight * from_part, b = to->weight * to_part, rest = a + b > 1.0e-6f ? a / (a + b) : 0.0f;
    int side, axis;

    made.weight = a + b;
    for (side = 0; side < COOP_ARMS; side++) {
        /* (one that weighs nothing may be the stance, which has no arms of its own) */
        made.arms[side] = a < 1.0e-6f ? to->arms[side] : b < 1.0e-6f ? from->arms[side] : CoopArmTurns_Raise(side, &from->arms[side], &to->arms[side], 1.0f - rest);
        for (axis = 0; axis < 3; axis++) {
            made.palms[side][axis] = mix(to->palms[side][axis], from->palms[side][axis], rest);
        }
    }
    made.body = blend_body(&from->body, &to->body, from_part, to_part);
    made.arrow = to->arrow;
    *out = made;
}
