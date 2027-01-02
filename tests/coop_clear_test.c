/* coop_clear_test: a co-op figure's weapon and arms kept out of its own body (game/coop_clear.h) */
#include "coop_clear.h"
#include "coop_stand.h"

enum { POINTS = 64 };

/* a blade's points, as a model has them, `z` from 10 behind the hand to 90 ahead; an axe's head is wide at its far end */
static void make_points(float points[POINTS][4]) {
    int i;

    for (i = 0; i < POINTS; i++) {
        points[i][0] = i % 4 < 2 ? 1.0f : 3.0f;
        points[i][2] = 10.0f - 100.0f * (float)(i / 4) / (float)(POINTS / 4 - 1);
        points[i][1] = i % 2 == 0 ? -1.0f : points[i][2] < -70.0f ? 20.0f : 1.0f;
        points[i][3] = 0.0f;
    }
}

static void outlines(void) {
    float points[POINTS][4];
    CoopOutline outline;
    int i;

    make_points(points);
    CHECK(CoopOutline_Of((const uint8_t *)points, POINTS, &outline));
    CHECK(fabsf(outline.from + 90.0f) < 0.01f && fabsf(outline.to - 10.0f) < 0.01f);
    CHECK(outline.high[0] > 19.0f && outline.high[COOP_OUTLINE_SLICES - 1] < 2.0f && outline.low[5] == -1.0f);
    for (i = 0; i < COOP_OUTLINE_SLICES; i++) {
        CHECK(fabsf(outline.middle[i] - 2.0f) < 0.01f);
    }
    CHECK(CoopOutline_Of((const uint8_t *)points, 4, &outline) == 0); /* all at one place along it: nothing held */
    CHECK(CoopOutline_Of(NULL, 0, &outline) == 0 && outline.from == 0.0f && outline.to == 0.0f);
    memmove(points[1], points[POINTS - 1], sizeof(points[1])); /* its ends and nothing between: a line between them */
    CHECK(CoopOutline_Of((const uint8_t *)points, 2, &outline) && outline.high[5] > outline.high[9]);
    make_points(points);
    points[POINTS / 2][1] = NAN;
    CHECK(CoopOutline_Of((const uint8_t *)points, POINTS, &outline) == 0 && outline.to == 0.0f);
    points[POINTS / 2][1] = 1.0e9f;
    CHECK(CoopOutline_Of((const uint8_t *)points, POINTS, &outline) == 0);
}

/* how near the blade's middle line comes to the middle line of the right thigh */
static float from_thigh(float bones[COOP_POSE_BONES][16]) {
    float least = 1.0e9f;
    int i, j, k;

    for (i = 0; i <= 50; i++) {
        float on[3], at[3];
        CoopBone_Point(bones[RIGHT_HELD], (const float[3]){0.0f, 0.0f, -90.0f * (float)i / 50.0f}, on);
        for (j = 0; j <= 50; j++) {
            for (k = 0; k < 3; k++) {
                at[k] = bones[RIGHT_THIGH][12 + k] + (bones[RIGHT_SHIN][12 + k] - bones[RIGHT_THIGH][12 + k]) * (float)j / 50.0f;
            }
            least = fminf(least, between(on, at));
        }
    }
    return least;
}

/* a blade drawn across the body through a thigh, a little further each time: it is out of it, and nothing jumps */
static void across_a_leg(void) {
    const float tip[3] = {0.0f, 0.0f, -90.0f};
    CoopOutline held;
    float last[COOP_POSE_BONES][16];
    int i, moved = 0;

    CoopOutline_Line(tip, &held);
    for (i = 0; i <= 100; i++) { /* (on to the hand itself before the belly) */
        const float wrist[3] = {-26.0f + 0.2f * (float)i, -84.0f, 8.0f};
        float bones[COOP_POSE_BONES][16], was[COOP_POSE_BONES][16], hand[3];

        stand(bones);
        CoopArm_Reach(COOP_ARM_RIGHT, wrist, bones);
        memcpy(was, bones, sizeof(was));
        CoopClear_Hand(COOP_ARM_RIGHT, &held, COOP_CLEAR_OF_BODY, 0.0f, bones); /* not at all */
        CHECK(memcmp(was, bones, sizeof(was)) == 0);
        CoopClear_Hand(COOP_ARM_RIGHT, &held, COOP_CLEAR_OF_BODY_AND_ARM, 1.0f, bones);
        CoopClear_Elbow(COOP_ARM_RIGHT, 1.0f, bones);
        check_sound(bones);
        check_limbs(bones, was);
        memcpy(hand, bones[RIGHT_HAND] + 12, sizeof(hand));
        moved += between(hand, was[RIGHT_HAND] + 12) > 1.0f;
        CHECK(from_thigh(bones) > 5.0f);
        CHECK(i == 0 || between(hand, last[RIGHT_HAND] + 12) < 4.0f);
        memcpy(last, bones, sizeof(last));
    }
    CHECK(moved > 20);
}

/* what is clear already stays where it is */
static void clear_already(void) {
    const float tip[3] = {0.0f, 0.0f, -90.0f}, wrist[3] = {-40.0f, -110.0f, -25.0f};
    float bones[COOP_POSE_BONES][16], was[COOP_POSE_BONES][16];
    CoopOutline held;

    CoopOutline_Line(tip, &held);
    stand(bones);
    CoopArm_Reach(COOP_ARM_RIGHT, wrist, bones);
    memcpy(was, bones, sizeof(was));
    CoopClear_Hand(COOP_ARM_RIGHT, &held, COOP_CLEAR_OF_BODY_AND_ARM, 1.0f, bones);
    CoopClear_Elbow(COOP_ARM_RIGHT, 1.0f, bones);
    CHECK(memcmp(was, bones, sizeof(was)) == 0);
}

int main(void) {
    outlines();
    across_a_leg();
    clear_already();
    return 0;
}
