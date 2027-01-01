/* coop_arm.c: PC-only. (game/coop_arm.h) */
#include <math.h>
#include <string.h>

#include "coop_arm.h"
#include "coop_clear.h"
#include "coop_joints.h"

#define GROUND_CLEAR 3.0f      /* how far above the ground a weapon's point is kept */
#define SHOULDER_GIVES 5.0f    /* how far a shoulder comes forward after a hand that cannot reach */
#define FIST_GIVES 0.5f        /* (radians) how far from straight through a fist a haft may lie */
#define SLIDE_MOST 0.8f        /* of the way to the other hand */
#define SHIELD_MOVES 0.3f      /* of what the motion does with an empty arm, what one with a shield does */
#define BOW_LEANS 0.18f        /* (radians) its top to the side of the arrow */
#define BOW_LEANS_DOWN 0.9f   /* and how much more for a radian down */
#define STRING_AT_REST 0.35f   /* of how far from the grip the Equip screen's bow has it, which is half drawn and does not move */
#define STRING_DRAWN 1.9f

static const float x_axis[3] = {1.0f, 0.0f, 0.0f};

static float mix(float a, float b, float part) {
    return a + (b - a) * part;
}

static void mix3(const float a[3], const float b[3], float part, float out[3]) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = mix(a[i], b[i], part);
    }
}

static float dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static int unit(float v[3]) {
    float length = sqrtf(dot(v, v));
    int i;

    for (i = 0; i < 3 && length > 1.0e-4f; i++) {
        v[i] /= length;
    }
    return length > 1.0e-4f;
}

static float apart(const float a[3], const float b[3]) {
    const float way[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};

    return sqrtf(dot(way, way));
}

static float smooth(float from, float to, float at) {
    float part = fminf(fmaxf((at - from) / (to - from), 0.0f), 1.0f);

    return part * part * (3.0f - 2.0f * part);
}

static void palm_of(int side, float bones[COOP_POSE_BONES][16], float palm[3]) {
    CoopBone_Point(bones[coop_arm_bones[side].hand], coop_arm_bones[side].palm, palm);
}

/* what is held turned so, with its point `grip` in the palm */
static void put_held(int side, CoopTurn turn, const float grip[3], float bones[COOP_POSE_BONES][16]) {
    float *held = bones[coop_arm_bones[side].held], palm[3], off[3];
    int i;

    palm_of(side, bones, palm);
    CoopTurn_Put(turn, held);
    CoopTurn_Apply(turn, grip, off);
    for (i = 0; i < 3; i++) {
        held[12 + i] = palm[i] - off[i];
    }
}

/* ---- One arm as the motion has it ---------------------------------------------------------------------- */

static void bend_arm(int side, const CoopSwingPose *pose, float look, float part, float bones[COOP_POSE_BONES][16]) {
    const float *motion = &pose->at[side == COOP_ARM_RIGHT ? COOP_RIGHT_JOINTS : COOP_LEFT_JOINTS];
    float more[COOP_JOINTS];
    int i;

    for (i = 0; i < COOP_JOINTS; i++) {
        more[i] = motion[i] * part;
    }
    CoopJoints_Add(side, more, bones);
    CoopArm_Turn(side, CoopTurn_About(x_axis, -look * (1.0f - COOP_LOOK_CHEST) * pose->at[COOP_LOOKS] * part), bones);
}

/* The weapon turned in the fist, about the palm, and shifted through it */
static void grip_weapon(const CoopSwingPose *pose, float part, float bones[COOP_POSE_BONES][16]) {
    const int held[] = {RIGHT_HELD};
    const float tilt = part * pose->at[COOP_BLADE_TILT], slide = part * pose->at[COOP_RIGHT_SLIDE];
    float palm[3];
    int i;

    palm_of(COOP_ARM_RIGHT, bones, palm);
    CoopBones_TurnAbout(held, 1, palm, CoopTurn_About(bones[RIGHT_HAND], tilt), bones);
    for (i = 0; i < 3; i++) {
        bones[RIGHT_HELD][12 + i] -= slide * bones[RIGHT_HELD][8 + i];
    }
}

/* A weapon that would go into the ground (its player looks down, or the walk bends the knees): the arm stays as much higher */
static void keep_off_ground(const float tip[3], float part, float bones[COOP_POSE_BONES][16]) {
    int tries;

    for (tries = 0; tries < 3; tries++) {
        float at[3], across[3], below, far;

        CoopBone_Point(bones[RIGHT_HELD], tip, at);
        below = (at[1] + GROUND_CLEAR) * part;
        across[0] = at[2] - bones[RIGHT_SHOULDER][14];
        across[1] = 0.0f;
        across[2] = -(at[0] - bones[RIGHT_SHOULDER][12]);
        far = sqrtf(dot(across, across));
        if (below <= 0.0f || far < 10.0f || !unit(across)) {
            return;
        }
        CoopArm_Turn(COOP_ARM_RIGHT, CoopTurn_About(across, fminf(below / far, 0.6f)), bones);
    }
}

/* ---- The other hand on the same weapon ------------------------------------------------------------------ */

/* How a left hand holds what the right one has: where its palm is on it, and how the hand lies there */
typedef struct {
    float palm[3];
    float haft[3];  /* the weapon's length, in the hand */
    CoopTurn lies;  /* the hand on the weapon */
} Hold;

static Hold hold_of(float bones[COOP_POSE_BONES][16]) {
    CoopTurn hand = CoopTurn_Of(bones[LEFT_HAND]), weapon = CoopTurn_Of(bones[RIGHT_HELD]);
    Hold hold;

    palm_of(COOP_ARM_LEFT, bones, hold.palm);
    CoopBone_Inside(bones[RIGHT_HELD], hold.palm, hold.palm);
    CoopTurn_Apply(CoopTurn_Back(hand), bones[RIGHT_HELD] + 8, hold.haft);
    hold.lies = CoopTurn_Then(hand, CoopTurn_Back(weapon));
    return hold;
}

/* where the left wrist is with the hand this far (0 to 1) along the haft to the right one */
static void wrist_along(const Hold *hold, float along, float bones[COOP_POSE_BONES][16], float wrist[3]) {
    float right[3], palm[3], from[3];
    int i;

    palm_of(COOP_ARM_RIGHT, bones, right);
    CoopBone_Inside(bones[RIGHT_HELD], right, right);
    memcpy(palm, hold->palm, sizeof(palm));
    palm[2] = mix(palm[2], right[2], along);
    CoopBone_Point(bones[RIGHT_HELD], palm, wrist);
    palm_of(COOP_ARM_LEFT, bones, from);
    for (i = 0; i < 3; i++) {
        wrist[i] -= from[i] - bones[LEFT_HAND][12 + i];
    }
}

/* A hand that cannot reach its place on the haft slides along it until it can */
static void slide_into_reach(const Hold *hold, float length, float bones[COOP_POSE_BONES][16], float wrist[3]) {
    const float *shoulder = bones[LEFT_SHOULDER] + 12;
    float from = 0.0f, to = SLIDE_MOST;
    int halvings;

    wrist_along(hold, 0.0f, bones, wrist);
    for (halvings = 0; halvings < 8 && (halvings > 0 || apart(wrist, shoulder) > length); halvings++) {
        float half = 0.5f * (from + to);
        wrist_along(hold, half, bones, wrist);
        if (apart(wrist, shoulder) > length) {
            from = half;
        } else {
            to = half;
        }
    }
}

/* the shoulder, and the arm with it, comes after a hand a little out of its reach */
static void give_shoulder(const float wrist[3], float length, float bones[COOP_POSE_BONES][16]) {
    static const int arm[] = {LEFT_SHOULDER, LEFT_ARM, LEFT_FOREARM, LEFT_HAND, LEFT_HELD};
    const float *shoulder = bones[LEFT_SHOULDER] + 12;
    float way[3] = {wrist[0] - shoulder[0], wrist[1] - shoulder[1], wrist[2] - shoulder[2]};
    float give = fminf(fmaxf(sqrtf(dot(way, way)) - length, 0.0f), SHOULDER_GIVES);
    size_t i;
    int axis;

    if (!unit(way)) {
        return;
    }
    for (i = 0; i < sizeof(arm) / sizeof(arm[0]); i++) {
        for (axis = 0; axis < 3; axis++) {
            bones[arm[i]][12 + axis] += give * way[axis];
        }
    }
}

/* the least turn that brings a hand's `through` along the haft, or as near to it as a fist needs */
static CoopTurn close_on(const float through[3], const float haft[3], float gives) {
    float off = acosf(fminf(fmaxf(dot(through, haft), -1.0f), 1.0f));

    return off > gives ? CoopTurn_Between(CoopTurn_None(), CoopTurn_FromTo(through, haft), (off - gives) / off) : CoopTurn_None();
}

/* The left arm is where the motion has it, near the weapon; its hand closes on it. A fist goes round a haft: whichever way the
   stance has the hand on it, in the motion the haft goes through. Under a crossbow's stock it stays as it lay. `holds`, 0 to 1: how
   far the hand is to come to it at all */
static void take_hold(const CoopSwing *swing, Hold hold, float slide, float weight, float holds, float bones[COOP_POSE_BONES][16]) {
    static const int hand[] = {LEFT_HAND, LEFT_HELD};
    float through[3] = {0.0f, 0.0f, hold.haft[2] < 0.0f ? -1.0f : 1.0f}, wrist[3], about[3], length;
    CoopTurn now = CoopTurn_Of(bones[LEFT_HAND]), to;

    if (swing->hands == COOP_HANDS_CROSSBOW) {
        to = CoopTurn_Then(hold.lies, CoopTurn_Of(bones[RIGHT_HELD]));
    } else {
        mix3(hold.haft, through, weight, through);
        unit(through);
        CoopTurn_Apply(now, through, through);
        to = CoopTurn_Then(now, close_on(through, bones[RIGHT_HELD] + 8, FIST_GIVES * weight));
    }
    if (holds <= 0.0f) {
        return;
    }
    memcpy(about, bones[LEFT_HAND] + 12, sizeof(about));
    to = CoopTurn_Between(now, to, holds);
    CoopBones_TurnAbout(hand, 2, about, CoopTurn_Then(CoopTurn_Back(now), to), bones);
    hold.palm[2] -= slide;
    length = CoopArm_Length(COOP_ARM_LEFT, bones);
    slide_into_reach(&hold, length + SHOULDER_GIVES, bones, wrist);
    mix3(about, wrist, holds, wrist); /* (the wrist is still where it was) */
    give_shoulder(wrist, length, bones);
    CoopArm_Reach(COOP_ARM_LEFT, wrist, bones);
}

/* ---- A bow ---------------------------------------------------------------------------------------------- */

static const float bow_grip[3] = {-2.1f, 5.3f, -4.0f}, bow_string[3] = {-11.8f, -28.4f, -3.2f}; /* (in its own space, its top at -z) */
static const float arrow_rest[3] = {-2.1f, 5.3f, -10.0f}, arrow_nock[3] = {1.0f, 3.2f, 33.0f};    /* (the last in the arrow's) */

/* The bow bends until its string is this many times as far from the grip: its shape grows along the one way only */
static void bend_bow(float times, const float grip[3], float bow[16]) {
    float way[3] = {bow_string[0] - bow_grip[0], bow_string[1] - bow_grip[1], bow_string[2] - bow_grip[2]}, axis[3], off;
    int row, i;

    unit(way);
    off = (times - 1.0f) * dot(way, grip);
    for (i = 0; i < 3; i++) {
        axis[i] = way[0] * bow[i] + way[1] * bow[4 + i] + way[2] * bow[8 + i];
    }
    for (i = 0; i < 3; i++) {
        for (row = 0; row < 3; row++) {
            bow[row * 4 + i] += (times - 1.0f) * way[row] * axis[i];
        }
        bow[12 + i] -= off * axis[i]; /* (the grip stays in the hand) */
    }
}

/* the turn that takes a pair of ways, each square to the other, to another such pair */
static CoopTurn pair_to(const float a[3], const float b[3], const float to_a[3], const float to_b[3]) {
    CoopTurn first = CoopTurn_FromTo(a, to_a);
    float carried[3], side[3], angle;

    CoopTurn_Apply(first, b, carried);
    side[0] = carried[1] * to_b[2] - carried[2] * to_b[1];
    side[1] = carried[2] * to_b[0] - carried[0] * to_b[2];
    side[2] = carried[0] * to_b[1] - carried[1] * to_b[0];
    angle = atan2f(dot(side, to_a), dot(carried, to_b));
    return CoopTurn_Then(first, CoopTurn_About(to_a, angle));
}

static void square_to(const float line[3], float way[3]) {
    float along = dot(way, line);
    int i;

    for (i = 0; i < 3; i++) {
        way[i] -= along * line[i];
    }
    unit(way);
}

/* The bow upright before the left hand, its string to the right one; held aslant to shoot down, or its lower end would be in the leg */
static CoopTurn bow_upright(const float to_string[3], float look) {
    float way[3] = {bow_string[0] - bow_grip[0], bow_string[1] - bow_grip[1], bow_string[2] - bow_grip[2]}, top[3] = {0.0f, 0.0f, -1.0f};
    const float leans = BOW_LEANS + BOW_LEANS_DOWN * fmaxf(-look, 0.0f);
    float up[3] = {-sinf(leans), -cosf(leans), 0.0f};

    unit(way);
    square_to(way, top);
    square_to(to_string, up);
    return pair_to(way, top, to_string, up);
}

/* The bow, which the left arm holds out: its string goes with the right hand while that has an arrow on it, and the arrow
   lies from the string over the left hand */
static void hold_bow(const CoopSwingPose *pose, const float stance_grip[3], const float stance_arrow[3], float look, float part, float bones[COOP_POSE_BONES][16]) {
    static const float points[3] = {0.0f, 0.0f, -1.0f};
    const int gone = pose->at[COOP_ARROW_GONE] > 0.5f;
    float up = part * pose->at[COOP_DRAW], on = smooth(0.6f, 0.95f, up), grip[3], nock[3], left[3], right[3], rest[3], now[3], far, string_far, drawn = STRING_AT_REST;
    CoopTurn bow = CoopTurn_Of(bones[LEFT_HELD]), arrow = CoopTurn_Of(bones[RIGHT_HELD]);
    int i;

    palm_of(COOP_ARM_LEFT, bones, left);
    palm_of(COOP_ARM_RIGHT, bones, right);
    far = apart(left, right);
    string_far = apart(bow_grip, bow_string);
    for (i = 0; i < 3; i++) {
        now[i] = right[i] - left[i];
    }
    if (unit(now)) {
        bow = CoopTurn_Between(bow, bow_upright(now, look), smooth(0.0f, 1.0f, up));
    }
    mix3(stance_grip, bow_grip, up, grip);
    put_held(COOP_ARM_LEFT, bow, grip, bones);
    if (!gone) {
        drawn = mix(STRING_AT_REST, fminf(fmaxf(far / string_far, STRING_AT_REST), STRING_DRAWN), on);
    }
    CoopBone_Point(bones[LEFT_HELD], arrow_rest, rest);
    bend_bow(mix(1.0f, drawn, up), grip, bones[LEFT_HELD]);

    for (i = 0; i < 3; i++) {
        rest[i] -= right[i] + 40.0f * now[i]; /* (and on past the bow, or two hands close together would point it anywhere) */
    }
    if (unit(rest)) {
        CoopTurn_Apply(arrow, points, now);
        arrow = CoopTurn_Then(arrow, CoopTurn_Between(CoopTurn_None(), CoopTurn_FromTo(now, rest), smooth(0.0f, 1.0f, up)));
    }
    mix3(stance_arrow, arrow_nock, up, nock);
    put_held(COOP_ARM_RIGHT, arrow, nock, bones);
    if (gone) {
        memset(bones[RIGHT_HELD], 0, 12 * sizeof(float)); /* (the arrow has flown; a part of no size is not drawn) */
    }
}

/* A bow kept clear of the figure. What it and the arrow were turned to is from before they were drawn, and the hands then
   have them anew */
static void clear_bow(const CoopSwing *swing, const CoopSwingPose *pose, const float stance_grip[3], const float stance_arrow[3], float look, float part, float clear,
                      float bones[COOP_POSE_BONES][16]) {
    const CoopTurn bow = CoopTurn_Of(bones[LEFT_HELD]), arrow = CoopTurn_Of(bones[RIGHT_HELD]);

    hold_bow(pose, stance_grip, stance_arrow, look, part, bones);
    CoopClear_Hand(COOP_ARM_LEFT, &swing->left_holds, COOP_CLEAR_OF_BODY, clear, bones);
    CoopTurn_Put(bow, bones[LEFT_HELD]);
    CoopTurn_Put(arrow, bones[RIGHT_HELD]);
    hold_bow(pose, stance_grip, stance_arrow, look, part, bones);
}

/* ---- All of it ------------------------------------------------------------------------------------------ */

void CoopArms_Place(const CoopSwing *swing, const CoopSwingPose *pose, const CoopArmsWay *way, float stance[COOP_POSE_BONES][16],
                    float bones[COOP_POSE_BONES][16]) {
    const Hold hold = hold_of(stance);
    const float part = way->part, weight = part * pose->at[COOP_WEIGHT];
    /* (soon all of it: a blade is not to go half through a leg) */
    const float clear = part * fmaxf(fminf(1.0f, 3.0f * pose->at[COOP_WEIGHT]), way->moving);
    const float left = part * (1.0f - way->left_free) * (way->shielded ? SHIELD_MOVES : 1.0f);
    float bow_in_stance[3], arrow_in_stance[3];

    palm_of(COOP_ARM_LEFT, bones, bow_in_stance);
    CoopBone_Inside(bones[LEFT_HELD], bow_in_stance, bow_in_stance);
    palm_of(COOP_ARM_RIGHT, bones, arrow_in_stance);
    CoopBone_Inside(bones[RIGHT_HELD], arrow_in_stance, arrow_in_stance);

    bend_arm(COOP_ARM_RIGHT, pose, way->look, part, bones);
    bend_arm(COOP_ARM_LEFT, pose, way->look, left, bones);
    if (swing->hands != COOP_HANDS_BOW) {
        grip_weapon(pose, part, bones);
    }
    switch (swing->hands) {
    case COOP_HANDS_ONE:
        keep_off_ground(swing->file.tip, clear, bones);
        CoopClear_Hand(COOP_ARM_LEFT, NULL, COOP_CLEAR_OF_BODY, clear, bones);
        CoopClear_Hand(COOP_ARM_RIGHT, &swing->right_holds, COOP_CLEAR_OF_BODY_AND_ARM, clear, bones);
        break;
    case COOP_HANDS_TWO:
        keep_off_ground(swing->file.tip, clear, bones);
        CoopClear_Hand(COOP_ARM_RIGHT, &swing->right_holds, COOP_CLEAR_OF_BODY, clear, bones);
        take_hold(swing, hold, part * pose->at[COOP_LEFT_SLIDE], weight, part * (1.0f - way->left_free), bones);
        break;
    case COOP_HANDS_CROSSBOW:
        CoopClear_Hand(COOP_ARM_RIGHT, &swing->right_holds, COOP_CLEAR_OF_BODY, clear, bones);
        take_hold(swing, hold, part * pose->at[COOP_LEFT_SLIDE], weight, part * (1.0f - way->left_free), bones);
        break;
    case COOP_HANDS_BOW:
        clear_bow(swing, pose, bow_in_stance, arrow_in_stance, way->look, part, clear, bones);
        break;
    }
    CoopClear_Elbow(COOP_ARM_RIGHT, clear, bones);
    CoopClear_Elbow(COOP_ARM_LEFT, clear, bones);
}
