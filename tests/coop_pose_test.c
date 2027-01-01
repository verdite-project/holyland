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
        CHECK(frame < STOPS ? move.sway.lean.at > -0.02f : move.sway.lean.at < 0.02f || frame < STOPS + 10);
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

int main(int argc, char **argv) {
    static uint8_t file[FILE_BYTES], disc[0x10000];
    CoopSkeleton skeleton;
    CoopMove still = {0};
    float bones[COOP_POSE_BONES][16];
    int i;

    keep_balance(110.0f);
    keep_balance(257.0f);
    keep_balance(411.0f);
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
