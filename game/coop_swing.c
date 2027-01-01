/* coop_swing.c: PC-only. (game/coop_swing.h) The weapon's file is a PlayerArmFile (player/player.h) with a ModelFile and a
   MotionFile (model/model.h) in it. */
#include <math.h>
#include <string.h>

#include "coop_swing.h"
#include "coop_trunk.h"

#define PI 3.14159265f
#define DEGREE (PI / 180.0f)
#define FILE_MOST 0x100000u
#define MOTIONS_AT 0x10u
#define MOTION_ENTRY 0x10u
#define MOTION_HEAD 0x10u
#define PART_BYTES 0x10u
#define ANCHOR_BYTES 0x10u
#define TRAIL_POINTS 2u
#define FRAMES_MOST 300u
#define TIP_MOST 400.0f
#define HIPS_LEAD 2.0f  /* frames: a blow comes from the ground up */
#define CHEST_LEADS 1.0f
#define STEP_LEAST 2.0f /* a foot that goes no further than this turns where it is */
#define STEP_LIFTS 0.34f /* of how far it goes, how high */
#define LIFT_MOST 7.0f
#define KEY_APART 0.5f  /* frames, at least */
#define STRIKE_LASTS 5.0f /* frames at most, though some weapons go on hitting behind the blow */

/* ---- The weapon's file ------------------------------------------------------------------------------- */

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
    if (file.at == NULL || from > file.size || file.size - from < size) {
        return (Bytes){NULL, 0};
    }
    return (Bytes){file.at + from, size};
}

/* what follows an offset that the file has at `from` */
static Bytes pointed(Bytes file, size_t from) {
    Bytes pointer = within(file, from, 4);
    uint32_t at = pointer.at != NULL ? get32(pointer.at) : 0;

    return at != 0 && at <= file.size ? within(file, at, file.size - at) : (Bytes){NULL, 0};
}

/* A motion's bones are its chest, the right arm's four below it, and the left arm beside that; 0: not so */
static uint32_t next_bone(Bytes motion, uint32_t bone, size_t link) {
    Bytes part = within(motion, MOTION_HEAD + (size_t)bone * PART_BYTES, PART_BYTES);

    return part.at != NULL ? part.at[link] : 0;
}

static int left_holds(Bytes motion) {
    enum { CHILD = 3, SIBLING = 4 };
    uint32_t bone = next_bone(motion, next_bone(motion, 0, CHILD), SIBLING);
    int joint;

    for (joint = 0; joint < 3 && bone != 0; joint++) { /* elbow, wrist, what it holds */
        bone = next_bone(motion, bone, CHILD);
    }
    return bone != 0;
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
        if (fabsf(at[0]) < TIP_MOST && fabsf(at[1]) < TIP_MOST && fabsf(at[2]) < TIP_MOST && at[2] < tip[2]) { /* (not a NaN) */
            memcpy(tip, at, sizeof(at));
        }
    }
}

int CoopWeaponFile_Read(const uint8_t *data, size_t size, uint32_t count, CoopWeaponFile *out) {
    const Bytes file = {data, size};
    Bytes motions, head;
    uint32_t i;
    size_t at;

    memset(out, 0, sizeof(*out));
    motions = size <= FILE_MOST ? pointed(file, 0x1C) : (Bytes){NULL, 0};
    head = within(motions, 0, MOTIONS_AT);
    if (head.at == NULL || count > 2 || get32(head.at + 4) < count || get32(head.at + 4) > 32) {
        return 0;
    }
    at = MOTIONS_AT + (size_t)get32(head.at + 4) * MOTION_ENTRY;
    for (i = 0; i < count; i++) {
        Bytes motion = within(motions, at, MOTION_HEAD);
        if (motion.at == NULL || (motion = within(motions, at, get32(motion.at))).at == NULL || motion.size < MOTION_HEAD ||
            get16(motion.at + 12) == 0 || get16(motion.at + 12) > FRAMES_MOST) {
            return 0;
        }
        out->last_frame[i] = (float)get16(motion.at + 12);
        out->left_holds = i == 0 ? left_holds(motion) : out->left_holds;
        at += motion.size;
    }
    read_tip(pointed(file, 0x18), out->tip);
    return 1;
}

/* ---- The motion, fitted ------------------------------------------------------------------------------- */

static int is_length(int channel) {
    switch (channel) {
    case COOP_HIPS_LEFT: case COOP_HIPS_DOWN: case COOP_HIPS_AHEAD:
    case COOP_RIGHT_FOOT_AHEAD: case COOP_RIGHT_FOOT_LEFT: case COOP_LEFT_FOOT_AHEAD: case COOP_LEFT_FOOT_LEFT:
    case COOP_RIGHT_SLIDE: case COOP_LEFT_SLIDE: case COOP_LOOKS: case COOP_DRAW:
        return 1;
    default:
        return 0;
    }
}

/* the frame of its player's motion that a key's `when` is */
static float frame_of(float when, CoopSwingHit hit, float end) {
    if (when < 1.0f) {
        return when * hit.from;
    }
    return when < 2.0f ? hit.from + (when - 1.0f) * (hit.to - hit.from) : hit.to + (when - 2.0f) * (end - hit.to);
}

static void add_key(CoopCurve *curve, float frame, const float at[COOP_CHANNELS]) {
    uint32_t i = curve->count++;

    curve->when[i] = i > 0 ? fmaxf(frame, curve->when[i - 1] + KEY_APART) : frame;
    memcpy(curve->at[i], at, sizeof(curve->at[i]));
}

static void add_table_key(CoopCurve *curve, float frame, const CoopKey *key, const CoopSwingPose *stance) {
    float at[COOP_CHANNELS] = {0.0f};
    int i;

    for (i = 0; i < COOP_KEY_CHANNELS; i++) {
        at[i] = key->at[i] * (is_length(i) ? 1.0f : DEGREE) - stance->at[i];
    }
    at[COOP_WEIGHT] = 1.0f;
    add_key(curve, frame, at);
}

/* How each thing goes through each key: evenly, and never past a key that is its furthest (Fritsch and Carlson) */
static void smooth_through(CoopCurve *curve) {
    uint32_t i;
    int c;

    memset(curve->slope, 0, sizeof(curve->slope));
    for (i = 1; i + 1 < curve->count; i++) {
        float before = curve->when[i] - curve->when[i - 1], after = curve->when[i + 1] - curve->when[i];
        for (c = 0; c < COOP_CHANNELS; c++) {
            float in = (curve->at[i][c] - curve->at[i - 1][c]) / before, out = (curve->at[i + 1][c] - curve->at[i][c]) / after;
            if (in * out > 0.0f) {
                curve->slope[i][c] = 3.0f * (before + after) / ((2.0f * after + before) / in + (after + 2.0f * before) / out);
            }
        }
    }
}

static void make_curve(CoopCurve *curve, const CoopMotion *motion, const CoopSwing *swing, CoopSwingPart part) {
    static const float stance[COOP_CHANNELS];
    float done = swing->file.last_frame[part == COOP_SWING_LOOSE ? 1 : 0] + motion->recovers;
    const CoopSwingHit shot = {1.0f, 3.0f}; /* (of a bow's second motion, whose arrow goes at once) */
    uint32_t i, count = motion->count < COOP_CURVE_KEYS - 2 ? motion->count : COOP_CURVE_KEYS - 2;

    if (part != COOP_SWING_LOOSE) {
        add_key(curve, 0.0f, stance);
    }
    for (i = 0; i < count; i++) {
        add_table_key(curve, frame_of(motion->keys[i].when, part == COOP_SWING_LOOSE ? shot : swing->hit, done), &motion->keys[i], &swing->stance);
    }
    if (part != COOP_SWING_AIM) {
        add_key(curve, done, stance);
    }
    curve->length = part == COOP_SWING_AIM ? INFINITY : curve->when[curve->count - 1];
    smooth_through(curve);
}

/* where the stance has what the keys count from straight ahead and from a straight arm */
static void read_stance(float bones[COOP_POSE_BONES][16], CoopSwingPose *stance) {
    memset(stance, 0, sizeof(*stance));
    CoopTrunk_Of(bones, &stance->at[COOP_HIPS_YAW], &stance->at[COOP_CHEST_YAW]);
    CoopJoints_Of(COOP_ARM_RIGHT, bones, &stance->at[COOP_RIGHT_JOINTS]);
    CoopJoints_Of(COOP_ARM_LEFT, bones, &stance->at[COOP_LEFT_JOINTS]);
}

void CoopSwing_Make(CoopSwing *swing, const CoopMotions *motions, CoopHands hands, CoopSwingHit hit, const CoopWeaponFile *file,
                    float stance[COOP_POSE_BONES][16]) {
    memset(swing, 0, sizeof(*swing));
    swing->hands = hands;
    swing->file = *file;
    CoopOutline_Line(file->tip, &swing->right_holds);
    swing->hit.from = fminf(fmaxf(hit.from, 6.0f), file->last_frame[0]);
    swing->hit.to = swing->hit.from + fminf(fmaxf(hit.to - hit.from, 1.0f), STRIKE_LASTS);
    read_stance(stance, &swing->stance);
    if (motions->strike != NULL) {
        make_curve(&swing->curves[COOP_SWING_STRIKE], motions->strike, swing, COOP_SWING_STRIKE);
    } else {
        make_curve(&swing->curves[COOP_SWING_AIM], motions->aim, swing, COOP_SWING_AIM);
        make_curve(&swing->curves[COOP_SWING_LOOSE], motions->loose, swing, COOP_SWING_LOOSE);
    }
    swing->ready = 1;
}

/* ---- At a moment ------------------------------------------------------------------------------------- */

static float clamped(float v, float least, float most) {
    return fminf(fmaxf(v, least), most);
}

static uint32_t key_before(const CoopCurve *curve, float frame) {
    uint32_t i = 0;

    while (i + 2 < curve->count && frame >= curve->when[i + 1]) {
        i++;
    }
    return i;
}

static float curve_at(const CoopCurve *curve, int channel, float frame) {
    uint32_t i = key_before(curve, frame);
    float length = curve->when[i + 1] - curve->when[i], t = clamped((frame - curve->when[i]) / length, 0.0f, 1.0f), t2 = t * t, t3 = t2 * t;

    return curve->at[i][channel] * (2.0f * t3 - 3.0f * t2 + 1.0f) + curve->at[i + 1][channel] * (3.0f * t2 - 2.0f * t3) +
           length * (curve->slope[i][channel] * (t3 - 2.0f * t2 + t) + curve->slope[i + 1][channel] * (t3 - t2));
}

/* A foot goes from key to key in steps: off the ground between two places, and still at each */
static void place_foot(const CoopCurve *curve, int ahead, int lift, float frame, CoopSwingPose *pose) {
    uint32_t i = key_before(curve, frame);
    float t = clamped((frame - curve->when[i]) / (curve->when[i + 1] - curve->when[i]), 0.0f, 1.0f), part = t * t * (3.0f - 2.0f * t);
    const float *from = curve->at[i], *to = curve->at[i + 1];
    float far = hypotf(to[ahead] - from[ahead], to[ahead + 1] - from[ahead + 1]);
    int c;

    for (c = ahead; c < ahead + 2; c++) {
        pose->at[c] = from[c] + (to[c] - from[c]) * part;
    }
    pose->at[lift] = far > STEP_LEAST ? fminf(STEP_LIFTS * (far - STEP_LEAST), LIFT_MOST) * 4.0f * t * (1.0f - t) : 0.0f;
}

static float lead_of(int channel) {
    switch (channel) {
    case COOP_HIPS_YAW: case COOP_HIPS_PITCH: case COOP_HIPS_ROLL: case COOP_HIPS_LEFT: case COOP_HIPS_DOWN: case COOP_HIPS_AHEAD:
        return HIPS_LEAD;
    case COOP_CHEST_YAW: case COOP_CHEST_PITCH: case COOP_CHEST_ROLL:
        return CHEST_LEADS;
    default:
        return 0.0f;
    }
}

float CoopSwing_Length(const CoopSwing *swing, CoopSwingPart part) {
    return swing->curves[part].length;
}

void CoopSwing_Pose(const CoopSwing *swing, CoopSwingPart part, float frame, CoopSwingPose *pose) {
    const CoopCurve *curve = &swing->curves[part];
    int c;

    memset(pose, 0, sizeof(*pose));
    if (curve->count < 2) {
        return;
    }
    for (c = 0; c <= COOP_WEIGHT; c++) {
        pose->at[c] = curve_at(curve, c, frame + lead_of(c));
    }
    place_foot(curve, COOP_RIGHT_FOOT_AHEAD, COOP_RIGHT_FOOT_LIFT, frame, pose);
    place_foot(curve, COOP_LEFT_FOOT_AHEAD, COOP_LEFT_FOOT_LIFT, frame, pose);
    pose->at[COOP_ARROW_GONE] = part == COOP_SWING_LOOSE && frame < 0.6f * curve->length ? 1.0f : 0.0f;
}

void CoopSwing_Carry(const CoopSwing *swing, float part, CoopSwingPose *pose) {
    const CoopCurve *blow = &swing->curves[COOP_SWING_STRIKE];
    CoopSwingPose raised;

    if (swing->hands != COOP_HANDS_TWO || blow->count < 2) {
        return;
    }
    memcpy(raised.at, blow->at[1], sizeof(raised.at)); /* (the first after the stance) */
    CoopSwing_Blend(pose, 1.0f, &raised, part * (1.0f - pose->at[COOP_WEIGHT]), pose);
}

void CoopSwing_Blend(const CoopSwingPose *a, float a_part, const CoopSwingPose *b, float b_part, CoopSwingPose *out) {
    const float gone = b->at[COOP_ARROW_GONE];
    int c;

    for (c = 0; c < COOP_CHANNELS; c++) {
        out->at[c] = a->at[c] * a_part + b->at[c] * b_part;
    }
    out->at[COOP_ARROW_GONE] = gone; /* (it is there or it is not) */
}
