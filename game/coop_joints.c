/* coop_joints.c: PC-only. (game/coop_joints.h) */
#include <math.h>
#include <string.h>

#include "coop_joints.h"

#define PI 3.14159265f
#define TINY 1.0e-4f
#define STRAIGHTEST 0.995f       /* of an arm's length: an elbow never locks */
#define SHOULDER_TWISTS 0.35f    /* of the upper arm's turn, what its top takes: the rest is the elbow's end */
#define FOREARM_TWISTS 0.55f     /* of a roll, what the forearm takes; the hand has the rest */
#define GIRDLE_UP 3.2f           /* how far the shoulder goes after the arm: up with it, ahead with it, and across */
#define GIRDLE_AHEAD 3.0f
#define GIRDLE_ACROSS 1.5f

const CoopArmBones coop_arm_bones[COOP_ARMS] = {
    {RIGHT_SHOULDER, RIGHT_ARM, RIGHT_FOREARM, RIGHT_HAND, RIGHT_HELD, {1.2f, 12.0f, -1.0f}},
    {LEFT_SHOULDER, LEFT_ARM, LEFT_FOREARM, LEFT_HAND, LEFT_HELD, {-1.2f, 12.0f, -1.0f}},
};

static const float along[3] = {0.0f, 1.0f, 0.0f}; /* every bone of an arm */
static const float x_axis[3] = {1.0f, 0.0f, 0.0f}, z_axis[3] = {0.0f, 0.0f, 1.0f};
/* The upper arm's easiest way, in the chest's space, and what it is raised and taken across about. Ways are measured from
   here, so that the one they cannot tell apart is right opposite, behind the back, where no arm goes */
static const float easy[3] = {-0.37198f, 0.27899f, -0.88532f};
static const float raise_about[3] = {-0.92193f, 0.0f, 0.38736f};
static const float across_about[3] = {-0.10807f, -0.96029f, -0.25721f};

static float dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static int unit(float v[3]) {
    float length = sqrtf(dot(v, v));
    int i;

    for (i = 0; i < 3 && length > TINY; i++) {
        v[i] /= length;
    }
    return length > TINY;
}

static float wrapped(float angle) {
    return angle - 2.0f * PI * roundf(angle / (2.0f * PI));
}

/* ---- Bones ------------------------------------------------------------------------------------------- */

void CoopBone_Point(const float bone[16], const float point[3], float out[3]) {
    const float in[3] = {point[0], point[1], point[2]}; /* (out may be the same) */
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = in[0] * bone[i] + in[1] * bone[4 + i] + in[2] * bone[8 + i] + bone[12 + i];
    }
}

void CoopBone_Inside(const float bone[16], const float at[3], float out[3]) {
    const float from[3] = {at[0] - bone[12], at[1] - bone[13], at[2] - bone[14]};
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = dot(from, bone + i * 4);
    }
}

void CoopBones_TurnAbout(const int *which, int count, const float about[3], CoopTurn turn, float bones[COOP_POSE_BONES][16]) {
    int i, axis;

    for (i = 0; i < count; i++) {
        float *bone = bones[which[i]], from[3];

        for (axis = 0; axis < 3; axis++) {
            from[axis] = bone[12 + axis] - about[axis];
            CoopTurn_Apply(turn, bone + axis * 4, bone + axis * 4);
        }
        CoopTurn_Apply(turn, from, from);
        for (axis = 0; axis < 3; axis++) {
            bone[12 + axis] = about[axis] + from[axis];
        }
    }
}

/* ---- Turns to joints and back ------------------------------------------------------------------------- */

static CoopTurn mirrored(int side, CoopTurn t) {
    return side == COOP_ARM_RIGHT ? t : (CoopTurn){t.x, -t.y, -t.z, t.w};
}

/* a bone's turn on another, a left arm's as a right one's */
static CoopTurn on(int side, const float bone[16], const float other[16]) {
    return mirrored(side, CoopTurn_Then(CoopTurn_Of(bone), CoopTurn_Back(CoopTurn_Of(other))));
}

static void put_on(int side, CoopTurn turn, const float other[16], float bone[16]) {
    CoopTurn_Put(CoopTurn_Then(mirrored(side, turn), CoopTurn_Of(other)), bone);
}

/* the way a turn takes its axis, as angles about two axes square to `from` */
static void swing_of(const float from[3], const float to[3], const float a[3], const float b[3], float out[2]) {
    float axis[3], angle = acosf(fminf(fmaxf(dot(from, to), -1.0f), 1.0f));

    cross(from, to, axis);
    if (!unit(axis)) {
        out[0] = out[1] = 0.0f;
        return;
    }
    out[0] = angle * dot(axis, a);
    out[1] = angle * dot(axis, b);
}

static CoopTurn swing_to(const float swing[2], const float a[3], const float b[3]) {
    float axis[3] = {swing[0] * a[0] + swing[1] * b[0], swing[0] * a[1] + swing[1] * b[1], swing[0] * a[2] + swing[1] * b[2]};
    float angle = sqrtf(dot(axis, axis));

    return unit(axis) ? CoopTurn_About(axis, angle) : CoopTurn_None();
}

static CoopTurn about_length(float angle) {
    return CoopTurn_About(along, angle);
}

/* how far a turn that leaves the bone's length where it is goes round it */
static float twist_of(CoopTurn t) {
    return wrapped(2.0f * atan2f(t.y, t.w));
}

/* An arm taken apart: its joints, and how the stance spreads each turn over the bones */
typedef struct {
    float joints[COOP_JOINTS];
    float elbow_turn; /* of the upper arm's turn, what only its lower end has */
    float hand_roll;  /* of the roll, the hand's */
} Apart;

static Apart take_apart(int side, float bones[COOP_POSE_BONES][16]) {
    const CoopArmBones *arm = &coop_arm_bones[side];
    CoopTurn upper = on(side, bones[arm->arm], bones[CHEST]), forearm = on(side, bones[arm->forearm], bones[arm->arm]),
             hand = on(side, bones[arm->hand], bones[arm->forearm]), rest;
    float way[3], swing[2];
    Apart out;

    CoopTurn_Apply(upper, along, way);
    swing_of(easy, way, raise_about, across_about, swing);
    out.joints[COOP_JOINT_RAISE] = swing[0];
    out.joints[COOP_JOINT_ACROSS] = swing[1];
    rest = CoopTurn_Then(CoopTurn_FromTo(along, easy), swing_to(swing, raise_about, across_about));

    CoopTurn_Apply(forearm, along, way);
    out.elbow_turn = atan2f(-way[0], -way[2]);
    out.joints[COOP_JOINT_TURN] = twist_of(CoopTurn_Then(upper, CoopTurn_Back(rest))) + out.elbow_turn;
    out.joints[COOP_JOINT_BEND] = acosf(fminf(fmaxf(way[1], -1.0f), 1.0f));
    rest = CoopTurn_Then(CoopTurn_About(x_axis, -out.joints[COOP_JOINT_BEND]), about_length(out.elbow_turn));

    hand = CoopTurn_Back(hand); /* (the wrist bends about the axes of a hand that is rolled) */
    CoopTurn_Apply(hand, along, way);
    swing_of(along, way, x_axis, z_axis, swing);
    out.joints[COOP_JOINT_WRIST_UP] = swing[0];
    out.joints[COOP_JOINT_WRIST_IN] = swing[1];
    out.hand_roll = -twist_of(CoopTurn_Then(hand, CoopTurn_Back(swing_to(swing, x_axis, z_axis))));
    out.joints[COOP_JOINT_ROLL] = twist_of(CoopTurn_Then(forearm, CoopTurn_Back(rest))) + out.hand_roll;
    return out;
}

void CoopJoints_Of(int side, float bones[COOP_POSE_BONES][16], float joints[COOP_JOINTS]) {
    Apart arm = take_apart(side, bones);

    memcpy(joints, arm.joints, sizeof(arm.joints));
}

/* the shoulder goes after the arm: it is lifted with an arm that is raised, and comes forward with one that reaches */
static void move_girdle(int side, CoopTurn before, CoopTurn after, float shoulder[3], const float chest[16]) {
    float from[3], to[3], more[3];
    int i;

    CoopTurn_Apply(mirrored(side, before), along, from);
    CoopTurn_Apply(mirrored(side, after), along, to);
    more[0] = GIRDLE_ACROSS * (to[0] - from[0]);
    more[1] = GIRDLE_UP * (to[1] - from[1]);
    more[2] = GIRDLE_AHEAD * (to[2] - from[2]);
    for (i = 0; i < 3; i++) {
        shoulder[i] += more[0] * chest[i] + more[1] * chest[4 + i] + more[2] * chest[8 + i];
    }
}

void CoopJoints_Add(int side, const float more[COOP_JOINTS], float bones[COOP_POSE_BONES][16]) {
    const CoopArmBones *arm = &coop_arm_bones[side];
    const int chain[] = {arm->shoulder, arm->arm, arm->forearm, arm->hand, arm->held};
    const Apart was = take_apart(side, bones);
    CoopTurn before = on(side, bones[arm->shoulder], bones[CHEST]), arm_on = on(side, bones[arm->arm], bones[arm->shoulder]),
             arm_twist = about_length(twist_of(arm_on)), held_on = on(side, bones[arm->held], bones[arm->hand]), upper, whole, forearm, hand;
    float places[5][3], swing[2], angles[COOP_JOINTS], turn = more[COOP_JOINT_TURN], roll = more[COOP_JOINT_ROLL];
    int i;

    for (i = 1; i < 5; i++) {
        CoopBone_Inside(bones[chain[i - 1]], bones[chain[i]] + 12, places[i]);
    }
    for (i = 0; i < COOP_JOINTS; i++) {
        angles[i] = was.joints[i] + more[i];
    }
    upper = CoopTurn_Then(CoopTurn_FromTo(along, easy), swing_to(angles, raise_about, across_about)); /* (RAISE and ACROSS) */
    whole = CoopTurn_Then(about_length(angles[COOP_JOINT_TURN] - was.elbow_turn), upper);
    arm_on = CoopTurn_Then(arm_on, CoopTurn_Back(arm_twist)); /* (what it has of its own besides, which the disc's stances do not) */
    upper = CoopTurn_Then(CoopTurn_Back(arm_twist), CoopTurn_Then(about_length(angles[COOP_JOINT_TURN] - was.elbow_turn - (1.0f - SHOULDER_TWISTS) * turn), upper));
    forearm = CoopTurn_Then(CoopTurn_Then(about_length(angles[COOP_JOINT_ROLL] - was.hand_roll - (1.0f - FOREARM_TWISTS) * roll),
                                          CoopTurn_About(x_axis, -angles[COOP_JOINT_BEND])), about_length(was.elbow_turn));
    swing[0] = angles[COOP_JOINT_WRIST_UP];
    swing[1] = angles[COOP_JOINT_WRIST_IN];
    hand = CoopTurn_Then(CoopTurn_Back(swing_to(swing, x_axis, z_axis)), about_length(was.hand_roll + (1.0f - FOREARM_TWISTS) * roll));

    move_girdle(side, before, upper, bones[arm->shoulder] + 12, bones[CHEST]);
    put_on(side, upper, bones[CHEST], bones[arm->shoulder]);
    CoopBone_Point(bones[arm->shoulder], places[1], bones[arm->arm] + 12);
    put_on(side, CoopTurn_Then(arm_on, whole), bones[CHEST], bones[arm->arm]);
    CoopBone_Point(bones[arm->arm], places[2], bones[arm->forearm] + 12);
    put_on(side, forearm, bones[arm->arm], bones[arm->forearm]);
    CoopBone_Point(bones[arm->forearm], places[3], bones[arm->hand] + 12);
    put_on(side, hand, bones[arm->forearm], bones[arm->hand]);
    CoopBone_Point(bones[arm->hand], places[4], bones[arm->held] + 12);
    put_on(side, held_on, bones[arm->hand], bones[arm->held]);
}

/* ---- The arm in space --------------------------------------------------------------------------------- */

void CoopArm_Turn(int side, CoopTurn turn, float bones[COOP_POSE_BONES][16]) {
    const CoopArmBones *arm = &coop_arm_bones[side];
    const float *shoulder = bones[arm->shoulder] + 12;
    const float about[3] = {shoulder[0], shoulder[1], shoulder[2]};
    const int all[] = {arm->shoulder, arm->arm, arm->forearm, arm->hand, arm->held};

    CoopBones_TurnAbout(all, 5, about, turn, bones);
}

static float apart(const float a[3], const float b[3]) {
    const float way[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};

    return sqrtf(dot(way, way));
}

float CoopArm_Length(int side, float bones[COOP_POSE_BONES][16]) {
    const CoopArmBones *arm = &coop_arm_bones[side];

    return STRAIGHTEST * (apart(bones[arm->shoulder] + 12, bones[arm->forearm] + 12) + apart(bones[arm->forearm] + 12, bones[arm->hand] + 12));
}

/* the elbow's inner angle for a hand this far from the shoulder */
static float elbow_angle(float upper, float lower, float distance) {
    return acosf(fminf(fmaxf((upper * upper + lower * lower - distance * distance) / (2.0f * upper * lower), -1.0f), 1.0f));
}

void CoopArm_Reach(int side, const float wrist[3], float bones[COOP_POSE_BONES][16]) {
    const CoopArmBones *arm = &coop_arm_bones[side];
    const int below[] = {arm->forearm, arm->hand, arm->held}, hand[] = {arm->hand, arm->held};
    const CoopTurn hand_was = CoopTurn_Of(bones[arm->hand]);
    float *shoulder = bones[arm->shoulder] + 12, *elbow = bones[arm->forearm] + 12, *now = bones[arm->hand] + 12;
    float to_shoulder[3], to_wrist[3], from[3], to[3], hinge[3], about[3], upper = apart(shoulder, elbow), lower = apart(elbow, now), distance;
    int i;

    if (upper < TINY || lower < TINY) {
        return;
    }
    for (i = 0; i < 3; i++) {
        to_shoulder[i] = shoulder[i] - elbow[i];
        to_wrist[i] = now[i] - elbow[i];
        about[i] = elbow[i];
    }
    distance = fminf(fmaxf(apart(shoulder, wrist), fabsf(upper - lower) + 2.0f), (upper + lower) * STRAIGHTEST);
    cross(to_shoulder, to_wrist, hinge);
    if (unit(hinge)) {
        float open = elbow_angle(upper, lower, distance) - elbow_angle(upper, lower, apart(shoulder, now));
        CoopBones_TurnAbout(below, 3, about, CoopTurn_About(hinge, open), bones);
    }
    for (i = 0; i < 3; i++) {
        from[i] = now[i] - shoulder[i];
        to[i] = wrist[i] - shoulder[i];
        about[i] = shoulder[i];
    }
    if (unit(from) && unit(to)) {
        CoopArm_Turn(side, CoopTurn_FromTo(from, to), bones);
    }
    memcpy(about, now, sizeof(about));
    CoopBones_TurnAbout(hand, 2, about, CoopTurn_Then(CoopTurn_Back(CoopTurn_Of(bones[arm->hand])), hand_was), bones);
}
