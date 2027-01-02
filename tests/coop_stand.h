/* coop_stand.h: the co-op figure's bones as the tests have them: standing straight, arms a little bent, a weapon in the right hand */
#ifndef COOP_STAND_H
#define COOP_STAND_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_joints.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))

static inline float between(const float *a, const float *b) {
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static inline void stand(float bones[COOP_POSE_BONES][16]) {
    static const float places[COOP_POSE_BONES][3] = {
        {0, -90, 0}, {-8, -88, 0}, {-10, -48, -1}, {-10, -8, 0}, {8, -88, 0}, {10, -48, -1}, {10, -8, 0}, {0, -95, 0}, {0, -110, 0}, {0, -145, 0}, {0, -155, 0},
        {-18, -138, 0}, {-18, -138, 0}, {-18, -110, 0}, {-18, -84, 0}, {-18, -72, 0}, {18, -138, 0}, {18, -138, 0}, {18, -110, 0}, {18, -84, 0}, {18, -72, 0}};
    static const float across[3] = {1.0f, 0.0f, 0.0f};
    int i;

    memset(bones, 0, COOP_POSE_BONES * sizeof(bones[0]));
    for (i = 0; i < COOP_POSE_BONES; i++) {
        bones[i][0] = bones[i][5] = bones[i][10] = bones[i][15] = 1.0f;
        memcpy(bones[i] + 12, places[i], sizeof(places[i]));
    }
    for (i = 0; i < COOP_ARMS; i++) {
        const int lower[] = {coop_arm_bones[i].forearm, coop_arm_bones[i].hand, coop_arm_bones[i].held};
        const float elbow[3] = {places[lower[0]][0], places[lower[0]][1], places[lower[0]][2]};
        CoopBones_TurnAbout(lower, 3, elbow, CoopTurn_About(across, -0.5f), bones); /* (ahead: a straight arm has no side to bend to) */
    }
}

/* both hands before the belly, on one haft */
static inline void stand_with_two_hands(float bones[COOP_POSE_BONES][16]) {
    static const float right[3] = {-7.0f, -104.0f, -28.0f}, left[3] = {7.0f, -98.0f, -26.0f};

    stand(bones);
    CoopArm_Reach(COOP_ARM_RIGHT, right, bones);
    CoopArm_Reach(COOP_ARM_LEFT, left, bones);
}

/* (what is held is not of one size: a bow bends, and an arrow that has flown has none) */
static inline void check_sound(float bones[COOP_POSE_BONES][16]) {
    int i, j;

    for (i = 0; i < COOP_POSE_BONES; i++) {
        for (j = 0; j < 3; j++) { /* (neither holds for a NaN) */
            const float length = between(bones[i] + j * 4, (const float[3]){0.0f, 0.0f, 0.0f});
            CHECK(fabsf(length - 1.0f) < (i == RIGHT_HELD || i == LEFT_HELD ? 1.5f : 0.01f) && fabsf(bones[i][12 + j]) < 600.0f);
        }
    }
}

static inline void check_limbs(float bones[COOP_POSE_BONES][16], float as[COOP_POSE_BONES][16]) {
    static const int limbs[][2] = {{RIGHT_ARM, RIGHT_FOREARM}, {RIGHT_FOREARM, RIGHT_HAND}, {LEFT_ARM, LEFT_FOREARM}, {LEFT_FOREARM, LEFT_HAND}};
    int i;

    for (i = 0; i < 4; i++) {
        CHECK(fabsf(between(bones[limbs[i][0]] + 12, bones[limbs[i][1]] + 12) - between(as[limbs[i][0]] + 12, as[limbs[i][1]] + 12)) < 0.05f);
    }
}

#endif
