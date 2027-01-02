/* coop_swing_test: a co-op figure's blows with its weapon (game/coop_swing.h, coop_motions.h, coop_trunk.h, coop_arm.h, coop_turn.h): every
   motion there is, played on a figure; a made-up weapon's file, the same with bytes changed and cut short, and, given them,
   the disc's own item_arm/iNNNN.arm */
#include "coop_arm.h"
#include "coop_stand.h"
#include "coop_trunk.h"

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

/* ---- Every motion ------------------------------------------------------------------------------------- */

static const CoopSwingHit hit = {17, 20};
static const CoopSwingHit heavy_hit = {29, 33}; /* (no slam is as quick as the others) */
static const CoopWeaponFile made_file = {{30, 30}, {0, 0, -100}, 0};

static const CoopHandle made_handle = {{0.0f, 0.0f}, 1.5f, 0.0f};

/* as the game has it before any motion plays: the handle through the right fist */
static void stand_holding(CoopHands hands, float stance[COOP_POSE_BONES][16]) {
    if (hands == COOP_HANDS_ONE) {
        stand(stance);
    } else {
        stand_with_two_hands(stance);
    }
    if (hands == COOP_HANDS_ONE || hands == COOP_HANDS_TWO) {
        CoopHandle_Seat(&made_handle, stance);
    }
}

/* the whole figure with this pose, as CoopMove_Matrices has it (its legs are left where they are) */
static void place(const CoopSwing *swing, const CoopSwingPose *pose, float look, float stance[COOP_POSE_BONES][16], float bones[COOP_POSE_BONES][16]) {
    const CoopTrunkWay trunk = {.look = look, .part = 1.0f}; /* (the pose has its own weight) */
    const CoopArmsWay arms = {.look = look, .part = 1.0f, .handle = made_handle};

    memcpy(bones, stance, COOP_POSE_BONES * sizeof(bones[0]));
    CoopTrunk_Turn(pose, &swing->stance, &trunk, bones);
    CoopArms_Place(swing, pose, &arms, stance, bones);
}

/* how far the left palm is from the line through the haft, wherever along it */
static float off_haft(float bones[COOP_POSE_BONES][16]) {
    float palm[3];

    CoopBone_Point(bones[LEFT_HAND], coop_arm_bones[COOP_ARM_LEFT].palm, palm);
    CoopBone_Inside(bones[RIGHT_HELD], palm, palm);
    return hypotf(palm[0], palm[1]);
}

/* the left arm is as good as straight: what it reaches for may be further off than it can go */
static int stretched(float bones[COOP_POSE_BONES][16]) {
    return between(bones[LEFT_ARM] + 12, bones[LEFT_HAND] + 12) > 0.97f * CoopArm_Length(COOP_ARM_LEFT, bones);
}

/* One part of it from its first frame to its last: sound, no limb longer or shorter, no hand further in half a frame than JUMP_MOST,
   a second hand on the haft wherever it can reach it, and the stance again in the end */
static void play_part(const CoopSwing *swing, CoopSwingPart part, float look, float stance[COOP_POSE_BONES][16]) {
    const float OFF_HAFT_MOST = 1.0f;
    const float JUMP_MOST = 45.0f, end = part == COOP_SWING_AIM ? 60.0f : CoopSwing_Length(swing, part);
    float last[COOP_POSE_BONES][16];
    int half; /* frames */

    for (half = 0; half <= (int)ceilf(2.0f * end); half++) {
        float bones[COOP_POSE_BONES][16];
        CoopSwingPose pose;

        CoopSwing_Pose(swing, part, 0.5f * (float)half, &pose);
        CHECK(pose.at[COOP_WEIGHT] >= -0.001f && pose.at[COOP_WEIGHT] <= 1.001f);
        place(swing, &pose, look, stance, bones);
        check_sound(bones);
        check_limbs(bones, stance);
        if (half > 0) {
            const int comes_to_rest = part != COOP_SWING_AIM && 0.5f * (float)half > end - 1.0f; /* (into the stance, not onto it) */
            const float most = comes_to_rest ? 6.0f : JUMP_MOST;
            CHECK(between(bones[RIGHT_HAND] + 12, last[RIGHT_HAND] + 12) < most && between(bones[LEFT_HAND] + 12, last[LEFT_HAND] + 12) < most);
        }
        CHECK(swing->hands != COOP_HANDS_TWO || off_haft(bones) < OFF_HAFT_MOST || stretched(bones));
        memcpy(last, bones, sizeof(last));
    }
    if (part != COOP_SWING_AIM) {
        static const CoopSwingPose none;
        float rest[COOP_POSE_BONES][16];

        place(swing, &none, look, stance, rest); /* (the stance with the second hand on the haft) */
        CHECK(between(last[RIGHT_HAND] + 12, rest[RIGHT_HAND] + 12) < 3.0f && between(last[LEFT_HAND] + 12, rest[LEFT_HAND] + 12) < 3.0f);
    }
}

static void play(int number, CoopHands hands, CoopSwingHit at, const CoopWeaponFile *file) {
    static const float looks[] = {0.0f, 0.8f, -0.8f};
    const CoopMotions motions = CoopMotions_Of(number, hands);
    float stance[COOP_POSE_BONES][16];
    static CoopSwing swing;
    int i;

    stand_holding(hands, stance);
    CHECK((motions.strike != NULL) != (motions.aim != NULL && motions.loose != NULL));
    CoopSwing_Make(&swing, &motions, hands, at, file, stance);
    CHECK(swing.ready && swing.hands == hands);
    for (i = 0; i < 3; i++) {
        if (motions.strike != NULL) {
            play_part(&swing, COOP_SWING_STRIKE, looks[i], stance);
        } else {
            play_part(&swing, COOP_SWING_AIM, looks[i], stance);
            play_part(&swing, COOP_SWING_LOOSE, looks[i], stance);
        }
    }
}

static void every_motion(void) {
    static const int one_hand[] = {1000, 1002, 1004, 1005, 1010, 1037}, two_hands[] = {1013, 1014, 1015, 1018, 1024, 1060};
    int hands;
    size_t i;

    for (i = 0; i < sizeof(one_hand) / sizeof(one_hand[0]); i++) {
        play(one_hand[i], COOP_HANDS_ONE, hit, &made_file);
    }
    for (i = 0; i < sizeof(two_hands) / sizeof(two_hands[0]); i++) {
        play(two_hands[i], COOP_HANDS_TWO, two_hands[i] == 1018 ? heavy_hit : hit, &made_file);
    }
    for (hands = COOP_HANDS_BOW; hands <= COOP_HANDS_CROSSBOW; hands++) {
        play(1050, (CoopHands)hands, hit, &made_file);
    }
}

/* A blow runs out: its point is still on its way when its player's motion has struck, slows down over some frames rather than at once, and
   is brought back to the stance slower than it struck. (A hammer on the ground and a thrust's end do stop.) */
static void runs_out(void) {
    static const struct { int number; CoopHands hands; } cuts[] = {
        {1005, COOP_HANDS_ONE}, {1004, COOP_HANDS_ONE}, {1010, COOP_HANDS_ONE}, {1037, COOP_HANDS_ONE},
        {1013, COOP_HANDS_TWO}, {1014, COOP_HANDS_TWO}, {1015, COOP_HANDS_TWO}, {1024, COOP_HANDS_TWO},
    };
    enum { RUNS_OUT = 5, RESTS = 11 }; /* frames after it has struck */
    size_t i;

    for (i = 0; i < sizeof(cuts) / sizeof(cuts[0]); i++) {
        const CoopMotions motions = CoopMotions_Of(cuts[i].number, cuts[i].hands);
        float stance[COOP_POSE_BONES][16], last[3] = {0}, fastest = 0.0f, went_on = 0.0f, comes_back = 0.0f, before = 0.0f;
        CoopSwing swing;
        int frame;

        stand_holding(cuts[i].hands, stance);
        CoopSwing_Make(&swing, &motions, cuts[i].hands, hit, &made_file, stance);
        for (frame = (int)hit.from - 1; (float)frame <= CoopSwing_Length(&swing, COOP_SWING_STRIKE); frame++) {
            float bones[COOP_POSE_BONES][16], tip[3], went;
            CoopSwingPose pose;

            CoopSwing_Pose(&swing, COOP_SWING_STRIKE, (float)frame, &pose);
            place(&swing, &pose, 0.0f, stance, bones);
            CoopBone_Point(bones[RIGHT_HELD], made_file.tip, tip);
            went = (float)frame >= hit.from ? between(tip, last) : 0.0f;
            memcpy(last, tip, sizeof(last));
            fastest = fmaxf(fastest, went);
            if ((float)frame > hit.to && (float)frame <= hit.to + RUNS_OUT) {
                CHECK(went > 0.25f * before);
                went_on += went;
            } else if ((float)frame > hit.to + RESTS) {
                comes_back = fmaxf(comes_back, went);
            }
            before = went;
        }
        CHECK(went_on > 40.0f); /* (the least: a cut straight down, which ends low in front) */
        CHECK(comes_back < 0.75f * fastest);
    }
}

/* A blow has power: the weapon all but rests before it, is then faster with every frame until it strikes, and much faster than it was raised;
   and the foot that steps is down by then, for the body to push from */
static void strikes_hard(void) {
    static const struct { int number; CoopHands hands; } blows[] = {
        {1002, COOP_HANDS_ONE}, {1005, COOP_HANDS_ONE}, {1004, COOP_HANDS_ONE}, {1010, COOP_HANDS_ONE}, {1037, COOP_HANDS_ONE},
        {1013, COOP_HANDS_TWO}, {1014, COOP_HANDS_TWO}, {1015, COOP_HANDS_TWO}, {1018, COOP_HANDS_TWO}, {1024, COOP_HANDS_TWO},
    };
    const float RAISED_MOST = 0.75f, RESTS_MOST = 0.25f; /* parts of its speed when it strikes */
    size_t i;

    for (i = 0; i < sizeof(blows) / sizeof(blows[0]); i++) {
        const CoopMotions motions = CoopMotions_Of(blows[i].number, blows[i].hands);
        float stance[COOP_POSE_BONES][16], last[3] = {0}, raised = 0.0f, rests = INFINITY, strikes = 0.0f;
        CoopSwingPose down, struck;
        CoopSwing swing;
        int frame;

        stand_holding(blows[i].hands, stance);
        CoopSwing_Make(&swing, &motions, blows[i].hands, hit, &made_file, stance);
        for (frame = 0; (float)frame <= hit.to; frame++) {
            float bones[COOP_POSE_BONES][16], tip[3], went;
            CoopSwingPose pose;

            CoopSwing_Pose(&swing, COOP_SWING_STRIKE, (float)frame, &pose);
            place(&swing, &pose, 0.0f, stance, bones);
            CoopBone_Point(bones[RIGHT_HELD], made_file.tip, tip);
            went = frame > 0 ? between(tip, last) : 0.0f;
            memcpy(last, tip, sizeof(last));
            if ((float)frame > hit.from - 3.0f) {
                strikes = fmaxf(strikes, went);
            } else if ((float)frame > 0.5f * hit.from) {
                rests = fminf(rests, went);
            } else {
                raised = fmaxf(raised, went);
            }
        }
        CHECK(raised < RAISED_MOST * strikes);
        CHECK(rests < RESTS_MOST * strikes);
        CoopSwing_Pose(&swing, COOP_SWING_STRIKE, hit.from - 0.5f, &down);
        CoopSwing_Pose(&swing, COOP_SWING_STRIKE, hit.to, &struck);
        CHECK(fabsf(down.at[COOP_RIGHT_FOOT_AHEAD] - struck.at[COOP_RIGHT_FOOT_AHEAD]) < 1.0f);
        CHECK(fabsf(down.at[COOP_LEFT_FOOT_AHEAD] - struck.at[COOP_LEFT_FOOT_AHEAD]) < 1.0f);
    }
}

/* A blade strikes with its edge (y, of a model that lies as most do): what of its way is across the flat, while the blow is at its fastest and
   until it has run out */
static void edge_first(void) {
    static const struct { int number; CoopHands hands; } blades[] = {
        {1001, COOP_HANDS_ONE}, {1004, COOP_HANDS_ONE}, {1032, COOP_HANDS_ONE}, {1037, COOP_HANDS_ONE},
        {1013, COOP_HANDS_TWO}, {1014, COOP_HANDS_TWO}, {1015, COOP_HANDS_TWO}, {1026, COOP_HANDS_TWO},
    };
    const float FLAT_MOST = 0.6f; /* (37 degrees, in this made-up stance: in the real ones, which the motions are made for, they are nearer) */
    size_t i;

    for (i = 0; i < sizeof(blades) / sizeof(blades[0]); i++) {
        const CoopMotions motions = CoopMotions_Of(blades[i].number, blades[i].hands);
        float stance[COOP_POSE_BONES][16], tip[3], last[3] = {0};
        CoopSwing swing;
        int frame;

        stand_holding(blades[i].hands, stance);
        CoopSwing_Make(&swing, &motions, blades[i].hands, hit, &made_file, stance);
        for (frame = (int)hit.from - 1; (float)frame <= hit.to + 1.0f; frame++) {
            float bones[COOP_POSE_BONES][16], way[3], across = 0.0f, along = 0.0f;
            CoopSwingPose pose;
            int axis;

            CoopSwing_Pose(&swing, COOP_SWING_STRIKE, (float)frame, &pose);
            place(&swing, &pose, 0.0f, stance, bones);
            CoopBone_Point(bones[RIGHT_HELD], made_file.tip, tip);
            for (axis = 0; axis < 3; axis++) {
                way[axis] = tip[axis] - last[axis];
                across += way[axis] * bones[RIGHT_HELD][axis];
                along += way[axis] * bones[RIGHT_HELD][4 + axis];
            }
            if ((float)frame >= hit.from) {
                CHECK(along > 0.0f && fabsf(across) < FLAT_MOST * hypotf(across, along));
            }
            memcpy(last, tip, sizeof(last));
        }
    }
}

/* times no weapon has, but a file changed by a mod may: they still play */
static void odd_times(void) {
    static const CoopSwingHit odd[] = {{0, 0}, {20, 3}, {29, 30}, {200, 255}};
    size_t i;

    for (i = 0; i < sizeof(odd) / sizeof(odd[0]); i++) {
        const CoopMotions motions = CoopMotions_Of(1005, COOP_HANDS_ONE);
        float stance[COOP_POSE_BONES][16], bones[COOP_POSE_BONES][16];
        CoopSwing swing;
        int frame;

        stand(stance);
        CoopSwing_Make(&swing, &motions, COOP_HANDS_ONE, odd[i], &made_file, stance);
        for (frame = -5; frame < 320; frame++) {
            CoopSwingPose pose;
            CoopSwing_Pose(&swing, COOP_SWING_STRIKE, (float)frame, &pose);
            place(&swing, &pose, 0.0f, stance, bones);
            check_sound(bones);
        }
    }
}

/* the hand is higher looking up than down, when the blade strikes */
static void looking(void) {
    const CoopMotions motions = CoopMotions_Of(1005, COOP_HANDS_ONE);
    float stance[COOP_POSE_BONES][16], up[COOP_POSE_BONES][16], down[COOP_POSE_BONES][16];
    CoopSwingPose pose;
    CoopSwing swing;

    stand(stance);
    CoopSwing_Make(&swing, &motions, COOP_HANDS_ONE, hit, &made_file, stance);
    CoopSwing_Pose(&swing, COOP_SWING_STRIKE, hit.from, &pose);
    place(&swing, &pose, 0.7f, stance, up);
    place(&swing, &pose, -0.7f, stance, down);
    CHECK(up[RIGHT_HAND][13] < down[RIGHT_HAND][13] - 5.0f);
}

/* only a weapon for two hands is carried up, and no part of the way is the stance */
static void carried(void) {
    const CoopMotions motions = CoopMotions_Of(1042, COOP_HANDS_TWO);
    const CoopSwingPose none = {{0}};
    float stance[COOP_POSE_BONES][16];
    CoopSwingPose pose = none;
    CoopSwing swing;

    stand_with_two_hands(stance);
    CoopSwing_Make(&swing, &motions, COOP_HANDS_TWO, hit, &made_file, stance);
    CoopSwing_Carry(&swing, 0.0f, &pose);
    CHECK(memcmp(&pose, &none, sizeof(pose)) == 0);
    CoopSwing_Carry(&swing, 1.0f, &pose);
    CHECK(memcmp(&pose, &none, sizeof(pose)) != 0);
    pose = none;
    CoopSwing_Make(&swing, &motions, COOP_HANDS_ONE, hit, &made_file, stance);
    CoopSwing_Carry(&swing, 1.0f, &pose);
    CHECK(memcmp(&pose, &none, sizeof(pose)) == 0);
}

/* ---- A weapon's file ------------------------------------------------------------------------------------ */

static void good_file(void) {
    static uint8_t file[FILE_SIZE];
    CoopWeaponFile read;

    make_file(file, 1);
    CHECK(CoopWeaponFile_Read(file, FILE_SIZE, 2, &read));
    CHECK(read.last_frame[0] == LAST_FRAME && read.last_frame[1] == LAST_FRAME && read.left_holds && read.tip[2] == -100.0f);
    CHECK(!CoopWeaponFile_Read(file, FILE_SIZE, 3, &read));
    make_file(file, 0); /* nothing in the left hand: a crossbow */
    CHECK(CoopWeaponFile_Read(file, FILE_SIZE, 2, &read) && !read.left_holds);
}

/* What the reader must not do with a file that is not one: read past it (the sanitizer's part) or give what cannot be played */
static void bad_files(void) {
    static uint8_t good[FILE_SIZE];
    CoopWeaponFile read;
    unsigned seed = 1;
    int i, k;

    make_file(good, 1);
    CHECK(!CoopWeaponFile_Read(NULL, 0, 1, &read));
    for (i = 0; i < FILE_SIZE; i += i < 0x200 ? 1 : 37) { /* (a copy as long as it is, so that the sanitizer sees a byte past it) */
        uint8_t *cut = malloc((size_t)i + 1);
        CHECK(cut != NULL);
        memcpy(cut, good, (size_t)i);
        (void)CoopWeaponFile_Read(cut, (size_t)i, 2, &read);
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
        if (CoopWeaponFile_Read(bad, FILE_SIZE, 2, &read)) {
            CHECK(read.last_frame[0] >= 1.0f && read.last_frame[0] <= 300.0f && read.last_frame[1] >= 1.0f && read.last_frame[1] <= 300.0f);
            CHECK(fabsf(read.tip[0]) < 400.0f && fabsf(read.tip[1]) < 400.0f && fabsf(read.tip[2]) < 400.0f);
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

/* "hands,from,to,number,file": a weapon's, as weapon_defs has it (hands: CoopHands) */
static void disc_file(const char *what) {
    static uint8_t data[0x100000];
    int hands, from, to, number, at = 0;
    CoopWeaponFile read;
    FILE *file;
    size_t size;

    CHECK(sscanf(what, "%d,%d,%d,%d,%n", &hands, &from, &to, &number, &at) == 4 && at > 0);
    file = fopen(what + at, "rb");
    CHECK(file != NULL);
    size = fread(data, 1, sizeof(data), file);
    fclose(file);
    CHECK(CoopWeaponFile_Read(data, size, hands >= COOP_HANDS_BOW ? 2 : 1, &read));
    play(number, (CoopHands)hands, (CoopSwingHit){(float)from, (float)to}, &read);
}

int main(int count, char **names) {
    int i;

    turns();
    good_file();
    bad_files();
    every_motion();
    odd_times();
    runs_out();
    strikes_hard();
    edge_first();
    looking();
    carried();
    for (i = 1; i < count; i++) {
        disc_file(names[i]);
    }
    return 0;
}
