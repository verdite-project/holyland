/* coop_joints_test: a co-op figure's arm as its joints (game/coop_joints.h): bent, and read back as it was bent */
#include "coop_stand.h"

static float part_of(int seed, int i) { /* 0 to 1, the same each time */
    return (float)((seed * 7919 + i * 104729) % 1000) / 999.0f;
}

static void bend_and_read(void) {
    static const float least[COOP_JOINTS] = {-1.2f, -0.9f, -1.2f, 0.2f, -1.2f, -0.6f, -1.0f};
    static const float most[COOP_JOINTS] = {1.2f, 0.7f, 1.2f, 2.3f, 1.2f, 0.6f, 1.0f};
    int round, side, i;

    for (round = 0; round < 2000; round++) {
        for (side = 0; side < COOP_ARMS; side++) {
            float was[COOP_POSE_BONES][16], bones[COOP_POSE_BONES][16], joints[COOP_JOINTS], more[COOP_JOINTS], got[COOP_JOINTS], back[COOP_JOINTS];

            stand(was);
            memcpy(bones, was, sizeof(bones));
            CoopJoints_Of(side, bones, joints);
            for (i = 0; i < COOP_JOINTS; i++) {
                more[i] = least[i] + (most[i] - least[i]) * part_of(round, i) - joints[i];
                back[i] = -more[i];
            }
            CoopJoints_Add(side, more, bones);
            check_sound(bones);
            check_limbs(bones, was);
            CoopJoints_Of(side, bones, got);
            for (i = 0; i < COOP_JOINTS; i++) {
                CHECK(fabsf(got[i] - joints[i] - more[i]) < 0.01f);
            }
            CoopJoints_Add(side, back, bones);
            CHECK(between(bones[coop_arm_bones[side].held] + 12, was[coop_arm_bones[side].held] + 12) < 0.1f);
            CHECK(memcmp(bones[HEAD], was[HEAD], sizeof(was[HEAD])) == 0);
        }
    }
}

/* the same bends of both arms are one another's picture in a mirror */
static void mirror(void) {
    const float more[COOP_JOINTS] = {0.5f, -0.3f, 0.4f, 0.8f, -0.6f, 0.2f, 0.3f};
    float bones[COOP_POSE_BONES][16], right[COOP_JOINTS], left[COOP_JOINTS];
    int i;

    stand(bones);
    CoopJoints_Add(COOP_ARM_RIGHT, more, bones);
    CoopJoints_Add(COOP_ARM_LEFT, more, bones);
    CHECK(fabsf(bones[RIGHT_HAND][12] + bones[LEFT_HAND][12]) < 0.01f && fabsf(bones[RIGHT_HAND][13] - bones[LEFT_HAND][13]) < 0.01f &&
          fabsf(bones[RIGHT_HAND][14] - bones[LEFT_HAND][14]) < 0.01f);
    CoopJoints_Of(COOP_ARM_RIGHT, bones, right);
    CoopJoints_Of(COOP_ARM_LEFT, bones, left);
    for (i = 0; i < COOP_JOINTS; i++) {
        CHECK(fabsf(right[i] - left[i]) < 0.001f);
    }
}

/* a hand goes where it is sent when the arm is long enough, as far that way as it can when not, and keeps its turn */
static void reach(void) {
    const float near[3] = {-10.0f, -115.0f, -30.0f}, far[3] = {-18.0f, -138.0f, -900.0f};
    float was[COOP_POSE_BONES][16], bones[COOP_POSE_BONES][16];
    int i;

    stand(was);
    memcpy(bones, was, sizeof(bones));
    CoopArm_Reach(COOP_ARM_RIGHT, near, bones);
    CHECK(between(bones[RIGHT_HAND] + 12, near) < 0.05f);
    check_limbs(bones, was);
    CoopArm_Reach(COOP_ARM_RIGHT, far, bones);
    CHECK(between(bones[RIGHT_HAND] + 12, bones[RIGHT_ARM] + 12) <= CoopArm_Length(COOP_ARM_RIGHT, bones) + 0.01f);
    CHECK(bones[RIGHT_HAND][14] < -45.0f);
    check_sound(bones);
    check_limbs(bones, was);
    for (i = 0; i < 11; i++) {
        CHECK(fabsf(bones[RIGHT_HAND][i] - was[RIGHT_HAND][i]) < 0.001f);
    }
}

int main(void) {
    bend_and_read();
    mirror();
    reach();
    return 0;
}
