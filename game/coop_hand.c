/* coop_hand.c: PC-only. (game/coop_hand.h) The numbers are a right hand's: its length is y from the wrist, its palm faces x, the thumb is at -z.
   Every gauntlet's hand is of one size. */
#include <math.h>
#include <stddef.h>

#include "coop_hand.h"
#include "coop_joints.h"

#define DEGREE (3.14159265f / 180.0f)

typedef struct {
    float x, y;
} Place; /* across the fingers, which bend about z */

typedef struct {
    int number;
    CoopHandle handle;
} Known;

/* Measured from the models (menu/equip/iNNNN.mod) */
static const Known known[] = {
    {1001, {{0.2f, -0.1f}, 1.6f, 0.0f}},   {1002, {{0.0f, 0.0f}, 1.3f, 0.0f}},  {1003, {{0.0f, 0.2f}, 1.9f, 42.0f * DEGREE}},
    {1004, {{0.0f, 0.0f}, 1.3f, 42.0f * DEGREE}},  {1006, {{0.1f, 0.2f}, 1.6f, 0.0f}},  {1007, {{0.0f, -0.3f}, 1.3f, 0.0f}},
    {1008, {{0.4f, -0.1f}, 1.4f, 0.0f}},   {1009, {{0.2f, -0.2f}, 1.1f, 45.0f * DEGREE}}, {1010, {{0.3f, 0.6f}, 1.8f, 0.0f}},
    {1011, {{1.8f, 1.7f}, 1.8f, 0.0f}},    {1012, {{1.8f, 1.7f}, 1.8f, 0.0f}},  {1013, {{0.3f, 0.3f}, 1.8f, 0.0f}},
    {1014, {{1.1f, 0.6f}, 1.6f, 0.0f}},    {1015, {{1.1f, -0.6f}, 1.9f, 0.0f}}, {1017, {{1.6f, 2.9f}, 2.0f, 0.0f}},
    {1018, {{2.1f, 2.9f}, 1.9f, 0.0f}},    {1019, {{0.2f, -0.1f}, 1.6f, 0.0f}}, {1020, {{0.0f, 0.0f}, 1.3f, 42.0f * DEGREE}},
    {1021, {{2.1f, 1.0f}, 2.2f, 0.0f}},    {1022, {{1.6f, 0.4f}, 2.0f, 0.0f}},  {1023, {{1.9f, 0.6f}, 2.5f, 0.0f}},
    {1024, {{2.3f, 2.3f}, 1.9f, 0.0f}},    {1025, {{2.3f, 2.3f}, 1.9f, 0.0f}},  {1026, {{2.3f, 2.8f}, 1.8f, 0.0f}},
    {1027, {{2.4f, 1.1f}, 1.4f, 0.0f}},    {1028, {{2.8f, 0.0f}, 1.3f, 0.0f}},  {1032, {{1.3f, -1.0f}, 1.8f, 0.0f}},
    {1037, {{0.9f, 0.4f}, 1.8f, 45.0f * DEGREE}},  {1038, {{0.9f, 0.4f}, 1.8f, 45.0f * DEGREE}}, {1039, {{0.3f, 0.3f}, 1.8f, 0.0f}},
    {1040, {{1.1f, 0.6f}, 1.6f, 0.0f}},    {1041, {{1.1f, 0.6f}, 1.6f, 0.0f}},  {1042, {{1.9f, 0.7f}, 2.1f, 0.0f}},
};

CoopHandle CoopHandle_Of(int number) {
    static const CoopHandle most = {{1.0f, 0.5f}, 1.7f, 0.0f};
    static const CoopHandle none = {{0.0f, 0.0f}, 0.0f, 0.0f};
    size_t i;

    if (number == COOP_BARE_HANDS) {
        return none;
    }
    for (i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
        if (known[i].number == number) {
            return known[i].handle;
        }
    }
    return most;
}

void CoopHandle_Seat(const CoopHandle *handle, float bones[COOP_POSE_BONES][16]) {
    const CoopArmBones *arm = &coop_arm_bones[COOP_ARM_RIGHT];
    const int held[] = {arm->held};
    float palm[3], inside[3], now[3];
    int i;

    if (handle->radius <= 0.0f) {
        return;
    }
    CoopBone_Point(bones[arm->hand], arm->palm, palm);
    CoopBones_TurnAbout(held, 1, palm, CoopTurn_About(bones[arm->held] + 8, -handle->edge), bones);
    CoopBone_Inside(bones[arm->held], palm, inside);
    inside[0] = handle->middle[0]; /* (along the handle the hand stays where it was) */
    inside[1] = handle->middle[1];
    CoopBone_Point(bones[arm->held], inside, now);
    for (i = 0; i < 3; i++) {
        bones[arm->held][12 + i] += palm[i] - now[i];
    }
}

CoopGrips CoopGrips_Of(int number, CoopHands hands, int shielded) {
    CoopGrips grips = {{COOP_HAND_HOLDS, COOP_HAND_HOLDS}, CoopHandle_Of(number).radius};

    if (number == COOP_BARE_HANDS) {
        grips.shape[COOP_ARM_RIGHT] = COOP_HAND_FIST;
        grips.shape[COOP_ARM_LEFT] = shielded ? COOP_HAND_HOLDS : COOP_HAND_FIST;
    } else if (hands == COOP_HANDS_CROSSBOW || (hands == COOP_HANDS_ONE && !shielded)) {
        grips.shape[COOP_ARM_LEFT] = COOP_HAND_OPEN; /* (a crossbow's stock lies on it) */
    }
    return grips;
}

/* ---- The fingers ------------------------------------------------------------------------------------- */

#define KNUCKLES_Y 11.0f
#define FINGER_HALF 0.9f /* of a finger's thickness */

static float smooth(float from, float to, float at) {
    float part = fminf(fmaxf((at - from) / (to - from), 0.0f), 1.0f);

    return part * part * (3.0f - 2.0f * part);
}

/* A hand as it closes: what it closes on goes through `middle`, and the fingers' middle joints have come this far round it */
typedef struct {
    Place middle;
    float radius, joints_at;
    float beyond; /* of a finger's length beyond those joints, what is not tucked into the palm */
    float thumb[3]; /* how far its end comes */
} Closing;

/* y towards x, which is how a finger bends into the palm */
static Place turned(Place way, float angle) {
    const float s = sinf(angle), c = cosf(angle);

    return (Place){way.x * c + way.y * s, way.y * c - way.x * s};
}

/* (what is as far out behind the hand is a gauntlet's plate, and goes with the fingers) */
static int is_thumb(const float point[3]) {
    return point[2] < -5.6f && point[0] > 1.0f;
}

/* The thumb comes across the ends of the fingers */
static void close_thumb(const float by[3], float point[3]) {
    const float part = smooth(9.0f, 15.0f, point[1]);
    int i;

    for (i = 0; i < 3; i++) {
        point[i] += by[i] * part;
    }
}

/* A finger's first length, which the model has straight on from the hand, goes round what is held; the rest of it, which the model has bent
   towards the palm already, comes back on the other side */
static void close_finger(const Closing *closing, float point[3], float normal[3]) {
    const float joint = 18.6f - 3.4f * smooth(3.9f, 4.5f, point[2]); /* (the little one is shorter) */
    const float beyond_joint = smooth(0.3f, 2.0f, point[0]) * smooth(12.5f, 14.0f, point[1]);
    const float round = closing->joints_at * fminf(fmaxf((point[1] - KNUCKLES_Y) / (joint - KNUCKLES_Y), 0.0f), 1.1f);
    const float deep = point[0] < 0.0f ? point[0] * (1.0f - 0.45f * smooth(KNUCKLES_Y, 15.0f, point[1])) : point[0];
    const Place first = turned((Place){deep - closing->middle.x, fminf(point[1] - closing->middle.y, 0.0f)}, round);
    const Place rest = turned((Place){point[0] * closing->beyond - closing->middle.x, point[1] - joint + closing->radius + FINGER_HALF}, closing->joints_at);
    const Place faces = turned((Place){normal[0], normal[1]}, round + (closing->joints_at - round) * beyond_joint);

    point[0] = closing->middle.x + first.x + (rest.x - first.x) * beyond_joint;
    point[1] = closing->middle.y + first.y + (rest.y - first.y) * beyond_joint;
    normal[0] = faces.x;
    normal[1] = faces.y;
}

void CoopHand_Close(int side, CoopHandShape shape, float radius, float point[3], float normal[3]) {
    const float *palm = coop_arm_bones[COOP_ARM_RIGHT].palm, mirror = side == COOP_ARM_RIGHT ? 1.0f : -1.0f;
    const Closing fist = {{1.0f, palm[1]}, 0.9f, 94.0f * DEGREE, 0.6f, {-2.4f, -3.2f, 5.4f}};
    const Closing holds = {{palm[0], palm[1]}, fminf(fmaxf(radius, 1.2f), 2.6f), 88.0f * DEGREE, 1.0f, {-0.8f, -1.0f, 3.2f}};
    const Closing *closing = shape == COOP_HAND_FIST ? &fist : &holds;

    if (shape == COOP_HAND_OPEN) {
        return;
    }
    point[0] *= mirror;
    normal[0] *= mirror;
    if (is_thumb(point)) {
        close_thumb(closing->thumb, point);
    } else if (point[1] > KNUCKLES_Y) {
        close_finger(closing, point, normal);
    }
    point[0] *= mirror;
    normal[0] *= mirror;
}
