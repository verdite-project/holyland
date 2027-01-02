/* coop_hand_test: how a co-op figure's hands hold (game/coop_hand.h): a handle through the middle of the fist with its edge where the
   knuckles point, and a hand that closes round it */
#include "coop_arm.h"
#include "coop_stand.h"

static const float still[3] = {0.0f, 0.0f, 1.0f};

/* where a point of the open hand is in one of another shape */
static void closed(int side, CoopHandShape shape, float x, float y, float z, float out[3]) {
    float normal[3];

    memcpy(normal, still, sizeof(normal));
    out[0] = x;
    out[1] = y;
    out[2] = z;
    CoopHand_Close(side, shape, 1.8f, out, normal);
    CHECK(fabsf(normal[0]) + fabsf(normal[1]) < 1e-5f && fabsf(normal[2] - 1.0f) < 1e-5f); /* (fingers bend about z) */
}

/* the handle's line goes through the palm, and its edge lies along what was y, whatever the numbers the model has them at */
static void seated(void) {
    static const int numbers[] = {1001, 1003, 1014, 1037, 1026, 1017, 7};
    size_t i;

    for (i = 0; i < sizeof(numbers) / sizeof(numbers[0]); i++) {
        const CoopHandle handle = CoopHandle_Of(numbers[i]);
        const float edge[3] = {-sinf(handle.edge), cosf(handle.edge), 0.0f};
        float stance[COOP_POSE_BONES][16], bones[COOP_POSE_BONES][16], palm[3], inside[3], way = 0.0f;
        int axis;

        stand(stance);
        memcpy(bones, stance, sizeof(bones));
        CoopHandle_Seat(&handle, bones);
        check_sound(bones);
        CoopBone_Point(bones[RIGHT_HAND], coop_arm_bones[COOP_ARM_RIGHT].palm, palm);
        CoopBone_Inside(bones[RIGHT_HELD], palm, inside);
        CHECK(fabsf(inside[0] - handle.middle[0]) < 0.01f && fabsf(inside[1] - handle.middle[1]) < 0.01f);
        for (axis = 0; axis < 3; axis++) {
            way += (edge[0] * bones[RIGHT_HELD][axis] + edge[1] * bones[RIGHT_HELD][4 + axis]) * stance[RIGHT_HELD][4 + axis];
        }
        CHECK(way > 0.999f);
    }
}

static void bare_hands_hold_nothing(void) {
    const CoopHandle none = CoopHandle_Of(COOP_BARE_HANDS);
    float stance[COOP_POSE_BONES][16], bones[COOP_POSE_BONES][16];

    stand(stance);
    memcpy(bones, stance, sizeof(bones));
    CoopHandle_Seat(&none, bones);
    CHECK(none.radius == 0.0f && memcmp(bones, stance, sizeof(bones)) == 0);
}

static void closes(void) {
    const float *palm = coop_arm_bones[COOP_ARM_RIGHT].palm;
    float right[3], left[3], tip[3], joint[3], wrist[3];

    closed(COOP_ARM_RIGHT, COOP_HAND_OPEN, 5.0f, 18.5f, 0.0f, tip);
    CHECK(tip[0] == 5.0f && tip[1] == 18.5f);
    closed(COOP_ARM_RIGHT, COOP_HAND_HOLDS, 5.0f, 18.5f, 0.0f, tip);
    closed(COOP_ARM_RIGHT, COOP_HAND_HOLDS, 0.0f, 18.6f, 0.0f, joint);
    CHECK(tip[0] > palm[0] + 1.8f && tip[1] < palm[1]);     /* the finger's end has come round to the far side */
    CHECK(joint[1] > palm[1] + 1.0f && joint[1] < 15.0f); /* and the joint is in front of the handle, no longer far off */
    closed(COOP_ARM_RIGHT, COOP_HAND_FIST, 5.0f, 18.5f, 0.0f, tip);
    CHECK(tip[0] < 4.5f); /* tucked in */
    closed(COOP_ARM_RIGHT, COOP_HAND_FIST, 1.0f, 4.0f, 0.0f, wrist);
    CHECK(wrist[0] == 1.0f && wrist[1] == 4.0f);
    closed(COOP_ARM_RIGHT, COOP_HAND_HOLDS, 4.0f, 17.0f, 2.0f, right);
    closed(COOP_ARM_LEFT, COOP_HAND_HOLDS, -4.0f, 17.0f, 2.0f, left);
    CHECK(fabsf(right[0] + left[0]) < 1e-5f && fabsf(right[1] - left[1]) < 1e-5f);
}

static void which_hands(void) {
    CoopGrips grips = CoopGrips_Of(1001, COOP_HANDS_ONE, 0);
    CHECK(grips.shape[COOP_ARM_RIGHT] == COOP_HAND_HOLDS && grips.shape[COOP_ARM_LEFT] == COOP_HAND_OPEN);
    grips = CoopGrips_Of(1001, COOP_HANDS_ONE, 1);
    CHECK(grips.shape[COOP_ARM_LEFT] == COOP_HAND_HOLDS);
    grips = CoopGrips_Of(1015, COOP_HANDS_TWO, 0);
    CHECK(grips.shape[COOP_ARM_RIGHT] == COOP_HAND_HOLDS && grips.shape[COOP_ARM_LEFT] == COOP_HAND_HOLDS);
    grips = CoopGrips_Of(COOP_BARE_HANDS, COOP_HANDS_ONE, 0);
    CHECK(grips.shape[COOP_ARM_RIGHT] == COOP_HAND_FIST && grips.shape[COOP_ARM_LEFT] == COOP_HAND_FIST);
}

int main(void) {
    seated();
    bare_hands_hold_nothing();
    closes();
    which_hands();
    return 0;
}
