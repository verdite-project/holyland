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

int main(int argc, char **argv) {
    static uint8_t file[FILE_BYTES], disc[0x10000];
    CoopSkeleton skeleton;
    CoopMove still = {0};
    float bones[COOP_POSE_BONES][16];
    int i;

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
