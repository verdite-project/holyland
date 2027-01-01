/* coop_swing_test: a co-op figure's blows with its weapon (game/coop_swing.h, coop_arm.h, coop_turn.h): a made-up weapon's
   motions, the same with bytes changed and cut short, and, given them, the disc's own item_arm/iNNNN.arm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_arm.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))

enum { PARTS = 9, KEYS = 3, VECTORS = 5 + PARTS * KEYS, LAST_FRAME = 30, MODEL_AT = 0x20, MODEL_SIZE = 0x30 };
enum { MOTION_SIZE = 0x10 + PARTS * 0x10 + PARTS * KEYS * 0x14 + VECTORS * 12 };
enum { MOTIONS_AT = MODEL_AT + MODEL_SIZE, FILE_SIZE = MOTIONS_AT + 0x10 + 2 * 0x10 + 2 * MOTION_SIZE };

static void put32(uint8_t *at, uint32_t v) {
    memcpy(at, &v, 4);
}

static void put16(uint8_t *at, uint16_t v) {
    memcpy(at, &v, 2);
}

static void put_floats(uint8_t *at, float x, float y, float z) {
    const float v[3] = {x, y, z};
    memcpy(at, v, sizeof(v));
}

/* The chest (0), the right arm with a weapon (1 to 4) and the left (5 to 7), which may hold something too (8) */
static void make_motion(uint8_t *at, int left_holds, float raised) {
    static const uint8_t child[PARTS] = {1, 2, 3, 4, 0, 6, 7, 8, 0}, sibling[PARTS] = {0, 5, 0, 0, 0, 0, 0, 0, 0};
    static const float places[5][3] = {{0, 0, 0}, {-18, -10, 0}, {0, 28, 0}, {18, -10, 0}, {0, 12, 0}};
    static const uint8_t place_of[PARTS] = {0, 1, 2, 2, 4, 3, 2, 2, 4};
    uint32_t keys = 0x10 + PARTS * 0x10, vectors = keys + PARTS * KEYS * 0x14;
    int part, key, i;

    put32(at, MOTION_SIZE);
    put32(at + 4, vectors);
    put16(at + 12, LAST_FRAME);
    at[14] = PARTS;
    for (i = 0; i < 5; i++) {
        put_floats(at + vectors + i * 12, places[i][0], places[i][1], places[i][2]);
    }
    for (part = 0; part < PARTS; part++) {
        uint8_t *record = at + 0x10 + part * 0x10;
        record[0] = KEYS;
        record[3] = part == 7 && !left_holds ? 0 : child[part];
        record[4] = sibling[part];
        put32(record + 8, keys + (uint32_t)part * KEYS * 0x12);
        for (key = 0; key < KEYS; key++) {
            uint8_t *k = at + keys + (part * KEYS + key) * 0x12;
            uint16_t turn = (uint16_t)(5 + part * KEYS + key);
            put16(k, (uint16_t)(key * LAST_FRAME / (KEYS - 1)));
            put16(k + 2, LAST_FRAME / (KEYS - 1));
            put16(k + 4, place_of[part]);
            put16(k + 10, turn);
            put_floats(at + vectors + turn * 12, part == 1 || part == 5 ? raised * (key == 1 ? 1.0f : 0.2f) : -0.4f, 0.1f * (float)key, 0.05f * (float)part);
        }
    }
}

static void make_file(uint8_t *file, int left_holds) {
    memset(file, 0, FILE_SIZE);
    put32(file + 8, 1);
    put32(file + 0x18, MODEL_AT);
    put32(file + 0x1C, MOTIONS_AT);
    put_floats(file + MODEL_AT + 0x10, 0, 0, -20);
    put_floats(file + MODEL_AT + 0x20, 0, 0, -100);
    put32(file + MOTIONS_AT + 4, 2);
    make_motion(file + MOTIONS_AT + 0x30, left_holds, -2.6f);
    make_motion(file + MOTIONS_AT + 0x30 + MOTION_SIZE, left_holds, -1.2f);
}

static int turn_sound(CoopTurn t) {
    return fabsf(t.x * t.x + t.y * t.y + t.z * t.z + t.w * t.w - 1.0f) < 0.01f;
}

/* a figure that stands straight, its arms down and a weapon in the right hand */
static void stand(float bones[COOP_POSE_BONES][16]) {
    static const float places[COOP_POSE_BONES][3] = {
        {0, -90, 0}, {-10, -88, 0}, {-10, -48, 0}, {-10, -8, 0}, {10, -88, 0}, {10, -48, 0}, {10, -8, 0}, {0, -95, 0}, {0, -110, 0}, {0, -145, 0}, {0, -155, 0},
        {-18, -138, 0}, {-18, -138, 0}, {-18, -110, 3}, {-18, -84, 0}, {-18, -72, 0}, {18, -138, 0}, {18, -138, 0}, {18, -110, 3}, {18, -84, 0}, {18, -72, 0}};
    int i;

    memset(bones, 0, COOP_POSE_BONES * sizeof(bones[0]));
    for (i = 0; i < COOP_POSE_BONES; i++) {
        bones[i][0] = bones[i][5] = bones[i][10] = bones[i][15] = 1.0f;
        memcpy(bones[i] + 12, places[i], sizeof(places[i]));
    }
}

static float between(const float *a, const float *b) {
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

/* Every part of it played through on the figure: finite, no limb longer or shorter, no hand further in half a frame than
   `jump_most`, and the stance again in the end */
static void play(const CoopSwing *swing, float look, float jump_most) {
    static const int limbs[][2] = {{RIGHT_ARM, RIGHT_FOREARM}, {RIGHT_FOREARM, RIGHT_HAND}, {LEFT_ARM, LEFT_FOREARM}, {LEFT_FOREARM, LEFT_HAND}};
    const int shoots = swing->grip == COOP_GRIP_BOW || swing->grip == COOP_GRIP_CROSSBOW;
    int part;

    for (part = shoots ? COOP_SWING_AIM : COOP_SWING_STRIKE; part <= (shoots ? COOP_SWING_LOOSE : COOP_SWING_STRIKE); part++) {
        float end = part == COOP_SWING_AIM ? 60.0f : CoopSwing_Length(swing, (CoopSwingPart)part), last[COOP_POSE_BONES][16] = {{0}}, rest[COOP_POSE_BONES][16];
        int half; /* frames */

        stand(rest);
        for (half = 0; half <= (int)(2.0f * end); half++) {
            float bones[COOP_POSE_BONES][16], frame = 0.5f * (float)half;
            CoopSwingPose pose;
            int i, j;

            CoopSwing_Pose(swing, (CoopSwingPart)part, frame, &pose);
            CHECK(pose.weight >= 0.0f && pose.weight <= 1.0f);
            CHECK(turn_sound(pose.arms[0].upper) && turn_sound(pose.arms[1].hand) && turn_sound(pose.arms[0].held));
            stand(bones);
            CoopArms_Place(swing, &pose, look, 1.0f, bones);
            for (i = 0; i < COOP_POSE_BONES; i++) {
                for (j = 0; j < 16; j++) {
                    CHECK(fabsf(bones[i][j]) < 600.0f); /* (not a NaN) */
                }
            }
            for (i = 0; i < 4; i++) {
                CHECK(fabsf(between(bones[limbs[i][0]] + 12, bones[limbs[i][1]] + 12) - between(rest[limbs[i][0]] + 12, rest[limbs[i][1]] + 12)) < 0.05f);
            }
            if (half > 0) {
                CHECK(between(bones[RIGHT_HAND] + 12, last[RIGHT_HAND] + 12) < jump_most && between(bones[LEFT_HAND] + 12, last[LEFT_HAND] + 12) < jump_most);
            }
            memcpy(last, bones, sizeof(last));
        }
        if (part != COOP_SWING_AIM) {
            CHECK(between(last[RIGHT_HAND] + 12, rest[RIGHT_HAND] + 12) < 1.0f && between(last[LEFT_HAND] + 12, rest[LEFT_HAND] + 12) < 1.0f);
        }
    }
}

static const CoopSwingHit hit = {17, 20};

static void made_up(void) {
    static uint8_t file[FILE_SIZE];
    static CoopSwing swing;
    const float ahead[3] = {0.0f, 0.0f, -1.0f};
    int grip;

    for (grip = COOP_GRIP_ONE_HAND; grip <= COOP_GRIP_BOW; grip++) {
        make_file(file, 1);
        CHECK(CoopSwing_Read(file, FILE_SIZE, (CoopGrip)grip, hit, &swing) && swing.grip == (CoopGrip)grip && swing.motions[0].frames == LAST_FRAME + 1);
        play(&swing, 0.0f, 30.0f);
        play(&swing, -1.0f, 30.0f);
    }
    CHECK(swing.motions[1].frames == LAST_FRAME + 1);
    make_file(file, 0); /* nothing in the left hand: a crossbow */
    CHECK(CoopSwing_Read(file, FILE_SIZE, COOP_GRIP_BOW, hit, &swing) && swing.grip == COOP_GRIP_CROSSBOW);
    play(&swing, 0.5f, 30.0f);

    CHECK(CoopSwing_Read(file, FILE_SIZE, COOP_GRIP_ONE_HAND, hit, &swing));
    CHECK(swing.tip[2] == -100.0f);
    { /* looking up lifts what it holds */
        float level[COOP_POSE_BONES][16], up[COOP_POSE_BONES][16], a[3], b[3];
        CoopSwingPose pose;
        CoopSwing_Pose(&swing, COOP_SWING_STRIKE, 17.0f, &pose);
        pose.arms[COOP_ARM_RIGHT].upper = CoopTurn_FromTo((const float[3]){0, 1, 0}, ahead);
        pose.weight = pose.body.looks = 1.0f;
        stand(level);
        stand(up);
        CoopArms_Place(&swing, &pose, 0.0f, 1.0f, level);
        CoopArms_Place(&swing, &pose, 0.7f, 1.0f, up);
        memcpy(a, level[RIGHT_FOREARM] + 12, sizeof(a));
        memcpy(b, up[RIGHT_FOREARM] + 12, sizeof(b));
        CHECK(b[1] < a[1] - 5.0f);
    }
}

/* What the reader must not do with a file that is not one: read past it (the sanitizer's part) or give what cannot be drawn */
static void bad_files(void) {
    static uint8_t good[FILE_SIZE];
    static CoopSwing swing;
    unsigned seed = 1;
    int i, k, grip;

    make_file(good, 1);
    CHECK(!CoopSwing_Read(NULL, 0, COOP_GRIP_ONE_HAND, hit, &swing));
    for (i = 0; i < FILE_SIZE; i += i < 0x200 ? 1 : 37) { /* (a copy as long as it is, so that the sanitizer sees a byte past it) */
        uint8_t *cut = malloc((size_t)i + 1);
        CHECK(cut != NULL);
        memcpy(cut, good, (size_t)i);
        for (grip = COOP_GRIP_ONE_HAND; grip <= COOP_GRIP_BOW; grip++) {
            if (!CoopSwing_Read(cut, (size_t)i, (CoopGrip)grip, hit, &swing)) {
                CHECK(swing.motions[0].frames == 0);
            }
        }
        free(cut);
    }
    for (i = 0; i < 6000; i++) {
        uint8_t *bad = malloc(FILE_SIZE);
        CHECK(bad != NULL);
        memcpy(bad, good, FILE_SIZE);
        for (k = 0; k < 1 + i % 4; k++) {
            uint32_t at;
            seed = seed * 1103515245u + 12345u;
            at = (seed >> 8) % (i % 3 == 0 ? FILE_SIZE : MOTIONS_AT + 0x30 + 0x10 + PARTS * 0x10 + 0x60);
            seed = seed * 1103515245u + 12345u;
            bad[at] = (uint8_t)(seed >> 16);
        }
        if (CoopSwing_Read(bad, FILE_SIZE, (CoopGrip)(i % 3), hit, &swing)) {
            CoopSwingPose pose;
            float bones[COOP_POSE_BONES][16];
            CoopSwing_Pose(&swing, i % 3 == COOP_GRIP_BOW ? COOP_SWING_AIM : COOP_SWING_STRIKE, (float)(i % 31), &pose);
            stand(bones);
            CoopArms_Place(&swing, &pose, 0.3f, 1.0f, bones);
            for (k = 0; k < COOP_POSE_BONES * 16; k++) {
                CHECK(isfinite(bones[k / 16][k % 16]));
            }
        }
        free(bad);
    }
}

static void turns(void) {
    const float x[3] = {1, 0, 0}, y[3] = {0, 1, 0}, down[3] = {0, -1, 0};
    float bone[16] = {0}, out[3];
    CoopTurn quarter = CoopTurn_About(x, 1.5707963f), half;

    CoopTurn_Put(CoopTurn_Then(quarter, CoopTurn_Back(quarter)), bone);
    CHECK(fabsf(bone[0] - 1.0f) < 1e-5f && fabsf(bone[5] - 1.0f) < 1e-5f && fabsf(bone[6]) < 1e-5f);
    half = CoopTurn_Between(CoopTurn_None(), quarter, 0.5f);
    CoopTurn_Put(CoopTurn_Then(half, half), bone);
    CoopTurn_Apply(quarter, y, out);
    CHECK(fabsf(out[0] - bone[4]) < 1e-4f && fabsf(out[1] - bone[5]) < 1e-4f && fabsf(out[2] - bone[6]) < 1e-4f);
    CoopTurn_Apply(CoopTurn_FromTo(y, down), y, out); /* right round: any way will do */
    CHECK(fabsf(out[1] + 1.0f) < 1e-4f);
}

/* "grip,from,to,file": a weapon's, as weapon_defs has it */
static void disc_file(const char *what) {
    static uint8_t data[0x100000];
    static CoopSwing swing;
    int grip, from, to, at = 0;
    FILE *file;
    size_t size;

    CHECK(sscanf(what, "%d,%d,%d,%n", &grip, &from, &to, &at) == 3 && at > 0);
    file = fopen(what + at, "rb");
    CHECK(file != NULL);
    size = fread(data, 1, sizeof(data), file);
    fclose(file);
    CHECK(CoopSwing_Read(data, size, (CoopGrip)grip, (CoopSwingHit){(float)from, (float)to}, &swing));
    /* (from this plain stance, not the weapon's own, a hand has further to go) */
    play(&swing, 0.0f, 45.0f);
    play(&swing, 0.8f, 45.0f);
    play(&swing, -0.8f, 45.0f);
}

int main(int count, char **names) {
    int i;

    turns();
    made_up();
    bad_files();
    for (i = 1; i < count; i++) {
        disc_file(names[i]);
    }
    return 0;
}
