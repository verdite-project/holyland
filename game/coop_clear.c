/* coop_clear.c: PC-only. (game/coop_clear.h) The body is rounded rods, as tools/coop_motions/solve.py has it. */
#include <math.h>
#include <string.h>

#include "coop_clear.h"
#include "coop_joints.h"

#define POINT_BYTES 16u
#define OUTLINE_MOST 400.0f  /* no weapon on the disc has a point further from the hand */
#define HELD_HALF 1.5f       /* half as thick as a blade or a haft is */
#define HAND_HALF 4.0f
#define FOREARM_HALF 2.0f    /* (it may press the flesh a little: an elbow far out bends the wrist) */
#define HAND_LONG 15.0f
#define SHIFT_MOST 32.0f     /* how far a hand is moved at most */
#define SWING_MOST 0.35f     /* (radians) and an elbow swung */
#define ROUNDS 12
#define TINY 1.0e-4f
#define BODY_RODS 10
#define ARM_RODS 3
#define LINES 3              /* along a held thing: its two edges, and between them */

typedef struct {
    float from[3], to[3], half;
    float way[3]; /* the way out of it that is taken when there is a choice, and how much more (its length, below 1) */
} Rod;

static float dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void less(const float a[3], const float b[3], float out[3]) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = a[i] - b[i];
    }
}

static void along(const float from[3], const float way[3], float part, float out[3]) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = from[i] + part * way[i];
    }
}

static float within(float v, float least, float most) {
    return fminf(fmaxf(v, least), most);
}

/* ---- What is held -------------------------------------------------------------------------------------- */

static int read_point(const uint8_t *points, uint32_t i, float at[3]) {
    memcpy(at, points + (size_t)i * POINT_BYTES, 3 * sizeof(float));
    return fabsf(at[0]) < OUTLINE_MOST && fabsf(at[1]) < OUTLINE_MOST && fabsf(at[2]) < OUTLINE_MOST; /* (not a NaN) */
}

/* what a slice no point is in has lies between its neighbours' that have some */
static void fill_slices(float slices[COOP_OUTLINE_SLICES], const uint8_t seen[COOP_OUTLINE_SLICES]) {
    int i, before = 0, after;

    for (i = 1; i < COOP_OUTLINE_SLICES; i++) { /* (the first and the last have the ends' own points) */
        if (seen[i]) {
            before = i;
            continue;
        }
        for (after = i; after < COOP_OUTLINE_SLICES - 1 && !seen[after]; after++) {
        }
        slices[i] = slices[before] + (slices[after] - slices[before]) * (float)(i - before) / (float)(after - before);
        before = i;
    }
}

int CoopOutline_Of(const uint8_t *points, uint32_t count, CoopOutline *outline) {
    uint8_t seen[COOP_OUTLINE_SLICES] = {0};
    float at[3], left[COOP_OUTLINE_SLICES], right[COOP_OUTLINE_SLICES];
    uint32_t i;

    memset(outline, 0, sizeof(*outline));
    for (i = 0; i < count; i++) {
        if (!read_point(points, i, at)) {
            memset(outline, 0, sizeof(*outline));
            return 0;
        }
        outline->from = i == 0 ? at[2] : fminf(outline->from, at[2]);
        outline->to = i == 0 ? at[2] : fmaxf(outline->to, at[2]);
    }
    if (outline->to - outline->from < 1.0f) {
        memset(outline, 0, sizeof(*outline));
        return 0;
    }
    for (i = 0; i < count; i++) {
        int slice;
        (void)read_point(points, i, at);
        slice = (int)lroundf((at[2] - outline->from) / (outline->to - outline->from) * (float)(COOP_OUTLINE_SLICES - 1));
        outline->low[slice] = seen[slice] ? fminf(outline->low[slice], at[1]) : at[1];
        outline->high[slice] = seen[slice] ? fmaxf(outline->high[slice], at[1]) : at[1];
        left[slice] = seen[slice] ? fminf(left[slice], at[0]) : at[0];
        right[slice] = seen[slice] ? fmaxf(right[slice], at[0]) : at[0];
        outline->middle[slice] = 0.5f * (left[slice] + right[slice]);
        seen[slice] = 1;
    }
    fill_slices(outline->low, seen);
    fill_slices(outline->high, seen);
    fill_slices(outline->middle, seen);
    return 1;
}

void CoopOutline_Line(const float tip[3], CoopOutline *outline) {
    int i;

    memset(outline, 0, sizeof(*outline));
    outline->from = fminf(tip[2], 0.0f);
    for (i = 0; i < COOP_OUTLINE_SLICES; i++) {
        outline->middle[i] = tip[0] * (1.0f - (float)i / (float)(COOP_OUTLINE_SLICES - 1));
        outline->low[i] = outline->high[i] = tip[1] * (1.0f - (float)i / (float)(COOP_OUTLINE_SLICES - 1));
    }
}

/* ---- The body ------------------------------------------------------------------------------------------ */

static Rod rod_between(const float from[3], const float to[3], float half) {
    Rod rod = {{from[0], from[1], from[2]}, {to[0], to[1], to[2]}, half, {0.0f, -0.25f, -0.6f}};

    return rod;
}

static Rod rod_in(const float from_bone[16], float x, float y, float z, const float to_bone[16], float to_x, float to_y, float to_z, float half) {
    const float a[3] = {x, y, z}, b[3] = {to_x, to_y, to_z};
    float from[3], to[3];

    CoopBone_Point(from_bone, a, from);
    CoopBone_Point(to_bone, b, to);
    return rod_between(from, to, half);
}

static void body_rods(float bones[COOP_POSE_BONES][16], Rod rods[BODY_RODS]) {
    const float *chest = bones[CHEST], *hips = bones[HIPS];
    int i;

    rods[0] = rod_between(bones[RIGHT_THIGH] + 12, bones[RIGHT_SHIN] + 12, 9.0f);
    rods[1] = rod_between(bones[LEFT_THIGH] + 12, bones[LEFT_SHIN] + 12, 9.0f);
    rods[2] = rod_between(bones[RIGHT_SHIN] + 12, bones[RIGHT_FOOT] + 12, 6.5f);
    rods[3] = rod_between(bones[LEFT_SHIN] + 12, bones[LEFT_FOOT] + 12, 6.5f);
    rods[4] = rod_in(hips, -7.0f, 2.0f, 0.0f, chest, -5.0f, -4.0f, 0.0f, 9.5f);
    rods[5] = rod_in(hips, 7.0f, 2.0f, 0.0f, chest, 5.0f, -4.0f, 0.0f, 9.5f);
    rods[6] = rod_in(chest, -7.0f, -4.0f, 0.0f, chest, -8.0f, -32.0f, 0.0f, 10.5f);
    rods[7] = rod_in(chest, 7.0f, -4.0f, 0.0f, chest, 8.0f, -32.0f, 0.0f, 10.5f);
    rods[8] = rod_between(bones[NECK] + 12, bones[HEAD] + 12, 7.0f);
    rods[9] = rod_in(bones[HEAD], 0.0f, -3.0f, -3.0f, bones[HEAD], 0.0f, -11.0f, -3.0f, 10.0f);
    for (i = 8; i < BODY_RODS; i++) { /* (a blade held back over the shoulder goes up from the head, not round its face) */
        rods[i].way[0] = -0.2f;
        rods[i].way[1] = -0.3f;
        rods[i].way[2] = 0.0f;
    }
}

static void arm_rods(int side, float bones[COOP_POSE_BONES][16], Rod rods[ARM_RODS]) {
    const CoopArmBones *arm = &coop_arm_bones[side];

    rods[0] = rod_between(bones[arm->arm] + 12, bones[arm->forearm] + 12, 5.5f);
    rods[1] = rod_between(bones[arm->forearm] + 12, bones[arm->hand] + 12, 4.6f);
    rods[2] = rod_in(bones[arm->hand], 0.0f, 0.0f, 0.0f, bones[arm->hand], 0.0f, HAND_LONG, 0.0f, 4.5f);
}

/* the points of two lines that are the nearest */
static void nearest(const float a[3], const float b[3], const float c[3], const float d[3], float on_first[3], float on_second[3]) {
    float u[3], v[3], w[3], uu, uv, vv, uw, vw, square, s, t;

    less(b, a, u);
    less(d, c, v);
    less(a, c, w);
    uu = dot(u, u) + TINY;
    uv = dot(u, v);
    vv = dot(v, v) + TINY;
    uw = dot(u, w);
    vw = dot(v, w);
    square = uu * vv - uv * uv;
    s = square > TINY * uu * vv ? within((uv * vw - vv * uw) / square, 0.0f, 1.0f) : 0.5f;
    t = within((uv * s + vw) / vv, 0.0f, 1.0f);
    s = within((uv * t - uw) / uu, 0.0f, 1.0f);
    along(a, u, s, on_first);
    along(c, v, t, on_second);
}

/* How far the line from `a` to `b` has to go to be out of a rod, 0 when it is, and which way: from the rod's middle outwards at its skin,
   and the more the rod's own way the deeper in it is, so that there is no side to jump between */
static float way_out(const Rod *rod, const float a[3], const float b[3], float half, float at[3], float way[3]) {
    const float reach = rod->half + half;
    float on_rod[3], off[3], length, forward, deep;
    int i;

    nearest(a, b, rod->from, rod->to, at, on_rod);
    less(at, on_rod, off);
    if (dot(off, off) >= reach * reach) {
        return 0.0f;
    }
    for (i = 0; i < 3; i++) {
        way[i] = off[i] / reach + (1.0f - dot(off, off) / (reach * reach)) * rod->way[i];
    }
    length = sqrtf(dot(way, way));
    if (length < TINY) {
        return 0.0f;
    }
    for (i = 0; i < 3; i++) {
        way[i] /= length;
    }
    forward = dot(off, way);
    deep = forward * forward - dot(off, off) + reach * reach;
    return sqrtf(fmaxf(deep, 0.0f)) - forward;
}

/* ---- Out of it ----------------------------------------------------------------------------------------- */

typedef struct {
    float from[3], to[3], half;
} Piece; /* of what is moved */

enum { PIECES = LINES * (COOP_OUTLINE_SLICES - 1) + 1 };

static int pieces_of(int side, const CoopOutline *held, float bones[COOP_POSE_BONES][16], Piece pieces[PIECES]) {
    const CoopArmBones *arm = &coop_arm_bones[side];
    const float fingers[3] = {0.0f, HAND_LONG, 0.0f};
    int count = 1, line, slice;

    memcpy(pieces[0].from, bones[arm->hand] + 12, sizeof(pieces[0].from));
    CoopBone_Point(bones[arm->hand], fingers, pieces[0].to);
    pieces[0].half = HAND_HALF;
    if (held == NULL || held->to <= held->from) {
        return count;
    }
    for (line = 0; line < LINES; line++) {
        const float part = (float)line / (float)(LINES - 1);
        float before[3] = {0.0f, 0.0f, 0.0f};
        for (slice = 0; slice < COOP_OUTLINE_SLICES; slice++) {
            const float in_hand[3] = {held->middle[slice], held->low[slice] + part * (held->high[slice] - held->low[slice]),
                                      held->from + (held->to - held->from) * (float)slice / (float)(COOP_OUTLINE_SLICES - 1)};
            float at[3];
            CoopBone_Point(bones[arm->held], in_hand, at);
            if (slice > 0) {
                memcpy(pieces[count].from, before, sizeof(before));
                memcpy(pieces[count].to, at, sizeof(at));
                pieces[count++].half = HELD_HALF;
            }
            memcpy(before, at, sizeof(before));
        }
    }
    return count;
}

/* the way out for the piece that is the deepest in, with all of them already moved by `shift` */
static float deepest(const Rod *rods, int rod_count, const Piece *pieces, int count, const float shift[3], float way[3]) {
    float most = 0.0f, from[3], to[3], at[3], out[3], far;
    int i, k;

    for (k = 0; k < count; k++) {
        along(pieces[k].from, shift, 1.0f, from);
        along(pieces[k].to, shift, 1.0f, to);
        for (i = 0; i < rod_count; i++) {
            far = way_out(&rods[i], from, to, pieces[k].half, at, out);
            if (far > most) {
                most = far;
                memcpy(way, out, sizeof(out));
            }
        }
    }
    return most;
}

void CoopClear_Hand(int side, const CoopOutline *held, CoopClearOf of, float part, float bones[COOP_POSE_BONES][16]) {
    Rod rods[BODY_RODS + ARM_RODS];
    Piece pieces[PIECES];
    float shift[3] = {0.0f, 0.0f, 0.0f}, way[3], wrist[3], far, length;
    const int count = pieces_of(side, held, bones, pieces), rod_count = of == COOP_CLEAR_OF_BODY_AND_ARM ? BODY_RODS + ARM_RODS : BODY_RODS;
    int round;

    body_rods(bones, rods);
    if (of == COOP_CLEAR_OF_BODY_AND_ARM) {
        arm_rods(side == COOP_ARM_RIGHT ? COOP_ARM_LEFT : COOP_ARM_RIGHT, bones, rods + BODY_RODS);
    }
    for (round = 0; round < ROUNDS && (far = deepest(rods, rod_count, pieces, count, shift, way)) > 0.0f; round++) {
        along(shift, way, far, shift);
    }
    length = sqrtf(dot(shift, shift));
    if (length < TINY || part <= 0.0f) {
        return;
    }
    along(bones[coop_arm_bones[side].hand] + 12, shift, part * fminf(1.0f, SHIFT_MOST / length), wrist);
    CoopArm_Reach(side, wrist, bones);
}

void CoopClear_Elbow(int side, float part, float bones[COOP_POSE_BONES][16]) {
    const CoopArmBones *arm = &coop_arm_bones[side];
    const int upper[] = {arm->shoulder, arm->arm, arm->forearm};
    const float *shoulder = bones[arm->shoulder] + 12, *hand = bones[arm->hand] + 12;
    const float about[3] = {shoulder[0], shoulder[1], shoulder[2]};
    float axis[3], swung = 0.0f, length;
    Rod rods[BODY_RODS];
    int round, i;

    less(hand, shoulder, axis);
    length = sqrtf(dot(axis, axis));
    if (length < 1.0f || part <= 0.0f) {
        return;
    }
    for (i = 0; i < 3; i++) {
        axis[i] /= length;
    }
    body_rods(bones, rods);
    for (round = 0; round < ROUNDS; round++) {
        float most = 0.0f, way[3] = {0.0f, 0.0f, 0.0f}, at[3] = {0.0f, 0.0f, 0.0f}, off[3], goes[3], lever, turn;
        for (i = 0; i < BODY_RODS; i++) {
            float here[3], out[3], far = way_out(&rods[i], bones[arm->forearm] + 12, bones[arm->hand] + 12, FOREARM_HALF, here, out);
            if (far > most) {
                most = far;
                memcpy(way, out, sizeof(way));
                memcpy(at, here, sizeof(at));
            }
        }
        less(at, about, off);
        goes[0] = axis[1] * off[2] - axis[2] * off[1];
        goes[1] = axis[2] * off[0] - axis[0] * off[2];
        goes[2] = axis[0] * off[1] - axis[1] * off[0];
        lever = dot(goes, goes);
        if (most <= 0.0f || lever < 9.0f) { /* (near the line, no swing moves it) */
            return;
        }
        turn = within(part * most * dot(way, goes) / lever, -SWING_MOST - swung, SWING_MOST - swung);
        swung += turn;
        CoopBones_TurnAbout(upper, 3, about, CoopTurn_About(axis, turn), bones);
    }
}
