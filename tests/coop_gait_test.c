/* coop_gait_test: how the co-op figure walks (game/coop_gait.h) and bends its legs to its feet (game/coop_leg.h), and
   what its body does with that (game/coop_sway.h): feet
   that stay where they came down, in every direction and at every speed the game has */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_gait.h"
#include "coop_leg.h"
#include "coop_sway.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))
#define PI 3.14159265f
#define FRAME (1.0f / 30.0f)

static const CoopFootHome homes[COOP_FEET] = {{{-4.0f, -11.0f, 20.0f}, 0.6f}, {{10.0f, -14.0f, -7.0f}, -0.3f}};

typedef struct {
    CoopGait gait;
    float at[3], facing;
} Walker;

/* one frame `ahead` and `aside` (to the figure's +x), in the figure's lengths a second, turning */
static void go(Walker *w, float ahead, float aside, float turn) {
    float s, c, travel[3];
    int i;

    w->facing += turn;
    s = sinf(w->facing);
    c = cosf(w->facing);
    travel[0] = (aside * c - ahead * s) * FRAME;
    travel[1] = 0.0f;
    travel[2] = (-ahead * c - aside * s) * FRAME;
    for (i = 0; i < 3; i++) {
        w->at[i] += travel[i];
    }
    CoopGait_Step(&w->gait, homes, travel, w->facing, FRAME);
}

/* walks on and checks what has to be so of every frame; returns the steps taken */
static int walk(Walker *w, int frames, float ahead, float aside, float turn, int may_fly) {
    int steps = 0, frame, i, last = -1;

    for (frame = 0; frame < frames; frame++) {
        float before[COOP_FEET][3];
        uint8_t was_lifted[COOP_FEET];
        CoopGaitPose pose;

        for (i = 0; i < COOP_FEET; i++) {
            was_lifted[i] = w->gait.feet[i].lifted;
            before[i][0] = w->gait.feet[i].place[0] + w->at[0];
            before[i][2] = w->gait.feet[i].place[2] + w->at[2];
        }
        go(w, ahead, aside, turn);
        CHECK(may_fly || !w->gait.feet[0].lifted || !w->gait.feet[1].lifted);
        for (i = 0; i < COOP_FEET; i++) {
            const CoopFoot *foot = &w->gait.feet[i];
            if (!foot->lifted && !was_lifted[i]) { /* on the ground: it has not slid */
                CHECK(hypotf(foot->place[0] + w->at[0] - before[i][0], foot->place[2] + w->at[2] - before[i][2]) < 0.05f);
            }
            if (was_lifted[i] && !foot->lifted) {
                CHECK(last != i || !w->gait.striding); /* the other one's turn (stopped short, one may step back) */
                last = i;
                steps++;
            }
        }
        CoopGait_Pose(&w->gait, homes, &pose);
        for (i = 0; i < COOP_FEET; i++) {
            CHECK(hypotf(pose.ankle[i][0], pose.ankle[i][2]) < 90.0f);
            CHECK(pose.ankle[i][1] < 0.5f && pose.ankle[i][1] > -60.0f); /* above the ground, below the hips */
            CHECK(fabsf(pose.foot_pitch[i]) < 0.8f);
        }
        if (w->gait.striding && frame > 20 && turn == 0.0f && hypotf(ahead, aside) >= 60.0f) { /* its legs pass each other, and are not spread */
            float apart = hypotf(pose.ankle[0][0] - pose.ankle[1][0], pose.ankle[0][2] - pose.ankle[1][2]);
            CHECK(apart > 10.0f && apart < 62.0f + 0.16f * hypotf(ahead, aside));
        }
    }
    return steps;
}

static void stop(Walker *w) {
    int i;

    walk(w, 45, 0.0f, 0.0f, 0.0f, 1);
    CHECK(!w->gait.striding);
    for (i = 0; i < COOP_FEET; i++) { /* back in the stance */
        CoopGaitPose pose;
        CoopGait_Pose(&w->gait, homes, &pose);
        CHECK(!w->gait.feet[i].lifted);
        CHECK(hypotf(pose.ankle[i][0] - homes[i].ankle[0], pose.ankle[i][2] - homes[i].ankle[2]) < 6.0f);
        CHECK(fabsf(pose.ankle[i][1] - homes[i].ankle[1]) < 0.01f);
    }
}

static void try_ways(void) {
    int way, speed;

    for (way = 0; way < 16; way++) {
        for (speed = 20; speed <= 420; speed += 20) {
            Walker w = {.facing = (float)way * 0.7f};
            float angle = (float)way * PI / 8.0f;
            int steps;

            go(&w, 0.0f, 0.0f, 0.0f);
            steps = walk(&w, 120, (float)speed * cosf(angle), (float)speed * sinf(angle), 0.0f, speed > 120);
            CHECK(steps >= 2 && steps <= 18); /* in four seconds: no one scurries */
            stop(&w);
        }
    }
}

static void try_turning(void) {
    Walker w = {0};

    go(&w, 0.0f, 0.0f, 0.0f);
    CHECK(walk(&w, 60, 0.0f, 0.0f, 0.0f, 0) == 0); /* standing, the feet are left alone */
    CHECK(walk(&w, 90, 0.0f, 0.0f, 0.06f, 0) >= 4); /* on the spot, it steps round */
    stop(&w);
    walk(&w, 200, 180.0f, 0.0f, 0.05f, 1); /* and in a circle */
    stop(&w);
}

static void try_jumps(void) {
    const float ways[][3] = {{5000.0f, 0.0f, 0.0f}, {NAN, 0.0f, 0.0f}, {0.0f, INFINITY, 0.0f}, {0.0f, 40.0f, 0.0f}};
    size_t n;
    int i;

    for (n = 0; n < sizeof(ways) / sizeof(ways[0]); n++) {
        Walker w = {0};
        CoopGaitPose pose;

        go(&w, 0.0f, 0.0f, 0.0f);
        walk(&w, 50, 150.0f, 0.0f, 0.0f, 1);
        CoopGait_Step(&w.gait, homes, ways[n], 0.0f, FRAME);
        CoopGait_Pose(&w.gait, homes, &pose);
        for (i = 0; i < COOP_FEET; i++) {
            CHECK(hypotf(hypotf(pose.ankle[i][0], pose.ankle[i][1]), pose.ankle[i][2]) < 100.0f); /* (nor a NaN) */
        }
    }
}

static void try_legs(void) {
    int round, i;

    srand(1);
    for (round = 0; round < 20000; round++) {
        float thigh[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -10, -91, 0, 1}, shin[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -12, -49, -3, 1};
        float foot[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -14, -12, 12, 1};
        float to[3], out[3] = {0.0f, 0.0f, -1.0f}, way[3], off, lengths[2];

        for (i = 0; i < 3; i++) {
            to[i] = (i == 1 ? -30.0f : 0.0f) + (float)(rand() % 1000 - 500) * 0.08f;
        }
        lengths[0] = hypotf(hypotf(shin[12] - thigh[12], shin[13] - thigh[13]), shin[14] - thigh[14]);
        lengths[1] = hypotf(hypotf(foot[12] - shin[12], foot[13] - shin[13]), foot[14] - shin[14]);
        off = hypotf(hypotf(to[0] - thigh[12], to[1] - thigh[13]), to[2] - thigh[14]);
        CoopLeg_Reach(thigh, shin, foot, to, out);
        if (off < (lengths[0] + lengths[1]) * 0.99f) {
            CHECK(hypotf(hypotf(foot[12] - to[0], foot[13] - to[1]), foot[14] - to[2]) < 0.05f);
        }
        CHECK(fabsf(hypotf(hypotf(shin[12] - thigh[12], shin[13] - thigh[13]), shin[14] - thigh[14]) - lengths[0]) < 0.01f);
        CHECK(fabsf(hypotf(hypotf(foot[12] - shin[12], foot[13] - shin[13]), foot[14] - shin[14]) - lengths[1]) < 0.01f);
        CoopLeg_KneeWay(thigh, shin, foot, way);
        CHECK(way[0] * out[0] + way[1] * out[1] + way[2] * out[2] > -0.01f); /* the knee on the side asked for */
        for (i = 0; i < 3; i++) {
            const float *row = thigh + i * 4, *next = thigh + (i + 1) % 3 * 4;
            CHECK(fabsf(row[0] * row[0] + row[1] * row[1] + row[2] * row[2] - 1.0f) < 0.001f);
            CHECK(fabsf(row[0] * next[0] + row[1] * next[1] + row[2] * next[2]) < 0.001f);
        }
    }
}

static void note_span(const float turn[3], float least[3], float most[3]) {
    int i;

    for (i = 0; i < 3; i++) {
        CHECK(fabsf(turn[i]) < 1.6f); /* (nor a NaN) */
        least[i] = fminf(least[i], turn[i]);
        most[i] = fmaxf(most[i], turn[i]);
    }
}

/* walking, no joint of the body is stiff; stopped, all of it comes to rest */
static void try_body(float speed) {
    enum { PARTS = 7 };
    float least[PARTS][3], most[PARTS][3];
    Walker w = {0};
    CoopSway sway = {0};
    CoopSwayPose pose;
    int frame, i;

    for (frame = 0; frame < 240; frame++) {
        go(&w, frame < 120 ? speed : 0.0f, 0.0f, 0.0f);
        CoopSway_Step(&sway, &w.gait, FRAME);
        CoopSway_Pose(&sway, &w.gait, &pose);
        if (frame == 60) {
            memset(least, 0x7F, sizeof(least)); /* (a great number, and its opposite) */
            for (i = 0; i < PARTS * 3; i++) {
                most[i / 3][i % 3] = -least[i / 3][i % 3];
            }
        }
        if (frame >= 60 && frame < 120) {
            const float *parts[PARTS] = {pose.hips, pose.waist, pose.chest, pose.neck, pose.shoulder[0], pose.forearm[0], pose.hand[0]};
            for (i = 0; i < PARTS; i++) {
                note_span(parts[i], least[i], most[i]);
            }
        }
    }
    for (i = 0; i < PARTS; i++) {
        float span = fmaxf(most[i][0] - least[i][0], fmaxf(most[i][1] - least[i][1], most[i][2] - least[i][2]));
        CHECK(span > 0.1f);
    }
    CHECK(fabsf(sway.lean[0].at) < 0.01f && fabsf(sway.lean[1].at) < 0.01f && fabsf(sway.trail.at) < 0.01f);
    CHECK(pose.loose < 0.01f && fabsf(pose.forearm[0][0]) < 0.05f);
}

int main(void) {
    try_legs();
    try_ways();
    try_turning();
    try_jumps();
    try_body(257.0f);
    try_body(411.0f);
    return 0;
}
