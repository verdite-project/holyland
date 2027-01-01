/* coop_pose_test: the co-op figure's stances and acts (game/coop_pose.h): a made-up skeleton, the same with bytes
   changed, and, given files, the disc's own menu/equip/aNNN.mi2 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_pose.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))
#define FILE_BYTES (0x10 + COOP_POSE_BONES * (0x40 + 2 * 0x80))

static void put32(uint8_t *at, uint32_t v) {
    memcpy(at, &v, 4);
}

static void put_float(uint8_t *at, float v) {
    memcpy(at, &v, 4);
}

/* a chain of 21 bones, each 10 up from the one before, the first 100 up */
static void make_chain(uint8_t *file) {
    int i, k;

    memset(file, 0, FILE_BYTES);
    put32(file + 12, 100);
    for (i = 0; i < COOP_POSE_BONES; i++) {
        uint8_t *node = file + 0x10 + i * 0x40;
        uint32_t keys = 0x10 + COOP_POSE_BONES * 0x40 + (uint32_t)i * 0x100;
        put32(node, 2);
        put32(node + 4, (uint32_t)i);
        put32(node + 0x30, keys);
        put32(node + 0x38, i + 1 < COOP_POSE_BONES ? 0x10 + (uint32_t)(i + 1) * 0x40 : 0);
        for (k = 0; k < 2; k++) {
            put32(file + keys + k * 0x80, k == 0 ? 99u << 16 : 99u);
            put_float(file + keys + k * 0x80 + 0x14, i == 0 ? -100.0f : -10.0f);
        }
    }
}

/* every act played through: finite, no bone far from the figure, turns that keep lengths */
static void play(const CoopSkeleton *skeleton) {
    int act, frame, bone;

    for (act = 0; act < 2 * COOP_ACT_COUNT; act++) { /* standing, then walking */
        const float travel[3] = {act < COOP_ACT_COUNT ? 0.0f : 2.0f, 0.0f, act < COOP_ACT_COUNT ? 0.0f : 7.0f};
        CoopMove move = {0};
        CoopMove_Begin(&move, (uint8_t)(act % COOP_ACT_COUNT));
        for (frame = 0; frame < 150; frame++) {
            float bones[COOP_POSE_BONES][16];
            CoopMove_Step(&move, skeleton, travel, 0.3f, 30.0f);
            CoopMove_Matrices(&move, skeleton, bones);
            for (bone = 0; bone < COOP_POSE_BONES; bone++) {
                const float *m = bones[bone];
                float length = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];
                CHECK(fabsf(length - 1.0f) < 0.001f);
                CHECK(fabsf(m[12]) < 500.0f && fabsf(m[13]) < 500.0f && fabsf(m[14]) < 500.0f);
            }
        }
        CHECK(move.act == (act % COOP_ACT_COUNT == COOP_ACT_DOWN ? COOP_ACT_DOWN : COOP_ACT_NONE));
        CHECK((fabsf(move.pitch) > 1.5f) == (act % COOP_ACT_COUNT == COOP_ACT_DOWN)); /* only the fallen lie, and stay */
    }
}

static void try_changed(const uint8_t *file) {
    int round, taken = 0;

    srand(1);
    for (round = 0; round < 20000; round++) {
        size_t size = round % 4 == 0 ? (size_t)rand() % FILE_BYTES : FILE_BYTES;
        uint8_t *copy = malloc(size + 1);
        CoopSkeleton skeleton;
        int changes = 1 + rand() % 4;

        CHECK(copy != NULL);
        memcpy(copy, file, size);
        while (changes-- > 0 && size > 0) {
            copy[(size_t)rand() % size] = (uint8_t)rand();
        }
        taken += CoopSkeleton_Read(copy, size, &skeleton);
        free(copy);
    }
    CHECK(taken > 0 && taken < 20000);
}

/* a body with legs, which stands twisted and bent to a side as the game's fighters do */
static void make_fighter(CoopSkeleton *fighter) {
    static const struct { int parent; float move[3], turn[3]; } made[COOP_POSE_BONES] = {
        {-1, {0, -96, 0}, {0, 0.4f, 0.05f}},
        {0, {-6, 0, 0}, {0}}, {1, {0, 42, 0}, {0.2f, 0, 0}}, {2, {0, 41, 0}, {0}},
        {0, {6, 0, 0}, {0}}, {4, {0, 42, 0}, {0.2f, 0, 0}}, {5, {0, 41, 0}, {0}},
        {0, {0, -5, 0}, {0}}, {7, {0, -15, 0}, {0.1f, 0.3f, -0.08f}}, {8, {0, -25, 0}, {0}}, {9, {0, -8, 0}, {0, -0.6f, 0}},
        {8, {0, -20, 0}, {0}}, {11, {-14, 0, 0}, {0}}, {12, {0, 25, 0}, {0}}, {13, {0, 22, 0}, {0}}, {14, {0, 5, 0}, {0}},
        {8, {0, -20, 0}, {0}}, {16, {14, 0, 0}, {0}}, {17, {0, 25, 0}, {0}}, {18, {0, 22, 0}, {0}}, {19, {0, 5, 0}, {0}},
    };
    int i;

    memset(fighter, 0, sizeof(*fighter));
    fighter->frames = 1;
    for (i = 0; i < COOP_POSE_BONES; i++) {
        fighter->order[i] = (uint8_t)i;
        fighter->bones[i].parent = made[i].parent;
        fighter->bones[i].key_count = 1;
        memcpy(fighter->bones[i].keys[0].move, made[i].move, sizeof(made[i].move));
        memcpy(fighter->bones[i].keys[0].turn, made[i].turn, sizeof(made[i].turn));
    }
}

/* Going ahead it faces ahead, leans to neither side, and keeps its trunk still, though the way it is told comes in fits;
   started and stopped, it does not swing back past upright */
static void keep_balance(float speed) {
    enum { CHEST = 8, BEGINS = 60, STOPS = 360, ENDS = 480 };
    CoopSkeleton fighter;
    CoopMove move = {0};
    float yaw_least = 9.0f, yaw_most = -9.0f, side_least = 9.0f, side_most = -9.0f, before[2] = {0.0f, 0.0f};
    int frame;

    make_fighter(&fighter);
    for (frame = 0; frame < ENDS; frame++) {
        static const float fits[6] = {1.0f, 1.3f, 0.8f, 0.8f, 1.1f, 1.0f};
        const float travel[3] = {0.0f, 0.0f, frame < STOPS ? -speed / 30.0f * fits[frame % 6] : 0.0f};
        float bones[COOP_POSE_BONES][16], yaw, side, fore;

        CoopMove_Step(&move, &fighter, travel, 0.0f, 30.0f);
        CoopMove_Matrices(&move, &fighter, bones);
        CHECK(frame < STOPS ? move.sway.lean[1].at < 0.02f : move.sway.lean[1].at > -0.02f || frame < STOPS + 10); /* (ahead is -z) */
        yaw = atan2f(bones[CHEST][8], bones[CHEST][10]);
        side = bones[CHEST][4];
        fore = bones[CHEST][6];
        if (frame >= BEGINS && frame < STOPS) {
            yaw_least = fminf(yaw_least, yaw);
            yaw_most = fmaxf(yaw_most, yaw);
            side_least = fminf(side_least, side);
            side_most = fmaxf(side_most, side);
            CHECK(frame < BEGINS + 2 || fabsf(fore - 2.0f * before[0] + before[1]) < 0.02f);
        }
        before[1] = before[0];
        before[0] = fore;
    }
    CHECK(fabsf(yaw_least + yaw_most) < 0.06f && yaw_most < 0.3f);
    CHECK(fabsf(side_least + side_most) < 0.03f && side_most < 0.12f);
}

static float part_along(const float from[16], const float to[16], const float axis[3]) {
    return (to[12] - from[12]) * axis[0] + (to[13] - from[13]) * axis[1] + (to[14] - from[14]) * axis[2];
}

/* A leg swings ahead and back from the hips, never far to a side; degrees */
static float splay(const float hips[16], const float thigh[16], const float shin[16]) {
    float x = shin[12] - thigh[12], y = shin[13] - thigh[13], z = shin[14] - thigh[14];
    return fabsf(asinf(part_along(thigh, shin, hips) / sqrtf(x * x + y * y + z * z))) * 57.3f;
}

/* Whichever way it goes, it goes as people do: legs in line with the hips, each arm with the other side's leg, and its
   face where the player looks */
static void go_every_way(float speed) {
    enum { THIGHS = 1, SHINS, FEET, SIDE = 3, HEAD = 10, RIGHT_ARM = 11, RIGHT_HAND = 14, LEFT_ARM = 16, LEFT_HAND = 19, WAYS = 24, BEGINS = 45, ENDS = 240 };
    CoopSkeleton fighter;
    int way, frame, side;

    make_fighter(&fighter);
    for (way = 0; way < WAYS; way++) {
        float angle = (float)way * 2.0f * 3.14159265f / (float)WAYS, together = 0.0f;
        const float travel[3] = {-sinf(angle) * speed / 30.0f, 0.0f, -cosf(angle) * speed / 30.0f};
        CoopMove move = {0};

        for (frame = 0; frame < ENDS; frame++) {
            float bones[COOP_POSE_BONES][16], stride, reach;

            CoopMove_Step(&move, &fighter, travel, 0.0f, 30.0f);
            CoopMove_Matrices(&move, &fighter, bones);
            if (frame < BEGINS) {
                continue;
            }
            for (side = 0; side < 2; side++) {
                CHECK(splay(bones[0], bones[THIGHS + side * SIDE], bones[SHINS + side * SIDE]) < 38.0f);
            }
            CHECK(fabsf(atan2f(bones[HEAD][8], bones[HEAD][10])) < 0.2f);
            stride = part_along(bones[FEET + SIDE], bones[FEET], bones[0] + 8);
            reach = part_along(bones[RIGHT_ARM], bones[RIGHT_HAND], bones[8] + 8) - part_along(bones[LEFT_ARM], bones[LEFT_HAND], bones[8] + 8);
            together += stride * reach;
        }
        CHECK(together < 0.0f);
    }
}

/* Turned from one way to another at once, as keys do, nothing of it jumps: no bone turns much faster or slower from one
   frame to the next */
static void change_ways(void) {
    enum { FRAMES = 4000, FOR = 18 };
    CoopSkeleton fighter;
    CoopMove move = {0};
    float velocity[2] = {0.0f, 0.0f}, to[2] = {0.0f, 0.0f}, last[COOP_POSE_BONES][16], now[COOP_POSE_BONES][16];
    float before[COOP_POSE_BONES] = {0.0f};
    int frame, bone, i, jumps = 0;

    make_fighter(&fighter);
    srand(3);
    for (frame = 0; frame < FRAMES; frame++) {
        float travel[3] = {0.0f, 0.0f, 0.0f};

        if (frame % FOR == 0) {
            float angle = (float)(rand() % 8) * 3.14159265f / 4.0f, speed = rand() % 9 == 0 ? 0.0f : rand() % 4 == 0 ? 411.0f : 257.0f;
            to[0] = sinf(angle) * speed;
            to[1] = cosf(angle) * speed;
        }
        for (i = 0; i < 2; i++) { /* (the game's player takes a quarter of a second to his speed) */
            velocity[i] += fmaxf(-40.0f, fminf(40.0f, to[i] - velocity[i]));
            travel[i * 2] = velocity[i] / 30.0f;
        }
        CoopMove_Step(&move, &fighter, travel, 0.0f, 30.0f);
        CoopMove_Matrices(&move, &fighter, now);
        for (bone = 0; bone < COOP_POSE_BONES && frame > 0; bone++) {
            float same = 0.0f, turned;
            for (i = 0; i < 11; i++) {
                same += now[bone][i] * last[bone][i];
            }
            turned = acosf(fmaxf(-1.0f, fminf(1.0f, (same - 1.0f) / 2.0f))) * 57.3f;
            jumps += frame > 1 && fabsf(turned - before[bone]) > 25.0f;
            before[bone] = turned;
        }
        memcpy(last, now, sizeof(last));
    }
    CHECK(jumps < FRAMES / 20);
}

int main(int argc, char **argv) {
    static uint8_t file[FILE_BYTES], disc[0x10000];
    CoopSkeleton skeleton;
    CoopMove still = {0};
    float bones[COOP_POSE_BONES][16];
    int i;

    keep_balance(110.0f);
    keep_balance(257.0f);
    keep_balance(411.0f);
    go_every_way(110.0f);
    go_every_way(257.0f);
    go_every_way(411.0f);
    change_ways();
    make_chain(file);
    CHECK(CoopSkeleton_Read(file, sizeof(file), &skeleton));
    CoopMove_Matrices(&still, &skeleton, bones);
    CHECK(fabsf(bones[COOP_POSE_BONES - 1][13] + 300.0f) < 0.01f);
    play(&skeleton);
    put32(file + 0x10 + 5 * 0x40 + 0x38, 0x10); /* a bone whose child is the first: no end */
    CHECK(!CoopSkeleton_Read(file, sizeof(file), &skeleton));
    make_chain(file);
    try_changed(file);
    for (i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        size_t size;
        CHECK(f != NULL);
        size = fread(disc, 1, sizeof(disc), f);
        fclose(f);
        CHECK(CoopSkeleton_Read(disc, size, &skeleton));
        play(&skeleton);
    }
    printf("%d stances of the disc's\n", argc - 1);
    return 0;
}
