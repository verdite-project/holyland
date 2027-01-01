/* coop_arm.c: PC-only. (game/coop_arm.h) */
#include <math.h>
#include <string.h>

#include "coop_arm.h"

#define PI 3.14159265f
#define TINY 1.0e-4f
#define STRAIGHTEST 0.995f     /* of an arm's length: an elbow never locks */
#define ELBOW_HINGE 0.45f      /* how much an elbow's side is its own hinge's, over where the motion has it */
#define SHOULDER_GIVES 6.0f    /* how far a shoulder comes forward after a hand that cannot reach */
#define HAFT_TILTS 0.6f        /* (radians) how far a weapon leans over in the right hand to bring its grip to the left */
#define GROUND_CLEAR 3.0f      /* how far above the ground a weapon's point is kept */
#define SHORTEST_BLADE 20.0f   /* (an empty hand and a crossbow have none to keep off the body) */
/* The Equip screen's bow is not the first person's: it lies this much further round its length (radians), its string is half
   drawn and does not move, and it is a hand's width off its own origin */
#define BOW_TURNED (-1.28f)
#define STRING_AT_REST 0.35f   /* of how far from the grip the Equip screen has it */
#define STRING_DRAWN 1.9f

typedef struct {
    int shoulder, arm, forearm, hand, held;
    float palm[3]; /* in the hand */
} Side;

static const Side sides[COOP_ARMS] = {
    {RIGHT_SHOULDER, RIGHT_ARM, RIGHT_FOREARM, RIGHT_HAND, RIGHT_HELD, {1.2f, 12.0f, -1.0f}},
    {LEFT_SHOULDER, LEFT_ARM, LEFT_FOREARM, LEFT_HAND, LEFT_HELD, {-1.2f, 12.0f, -1.0f}},
};

static float mix(float a, float b, float part) {
    return a + (b - a) * part;
}

static float length_of(const float v[3]) {
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static float apart(const float a[3], const float b[3]) {
    const float way[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};

    return length_of(way);
}

static int unit(float v[3]) {
    float length = length_of(v);
    int i;

    if (length < TINY) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        v[i] /= length;
    }
    return 1;
}

/* a point of a bone's own space in the figure's */
static void point_of(const float bone[16], const float point[3], float out[3]) {
    const float in[3] = {point[0], point[1], point[2]}; /* (out may be the same) */
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = in[0] * bone[i] + in[1] * bone[4 + i] + in[2] * bone[8 + i] + bone[12 + i];
    }
}

/* and the other way about (a bone's axes are of a unit's length) */
static void point_in(const float bone[16], const float at[3], float out[3]) {
    const float from[3] = {at[0] - bone[12], at[1] - bone[13], at[2] - bone[14]};
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = from[0] * bone[i * 4] + from[1] * bone[i * 4 + 1] + from[2] * bone[i * 4 + 2];
    }
}

/* An arm as it hangs in the stance: where each bone is on the one before, and how the arm's second bone lies on its first */
typedef struct {
    float arm[3], forearm[3], hand[3], held[3];
    CoopTurn arm_on_shoulder;
    CoopArmTurns turns;
} Hung;

static Hung hung(const Side *side, float bones[COOP_POSE_BONES][16]) {
    Hung was;

    point_in(bones[side->shoulder], bones[side->arm] + 12, was.arm);
    point_in(bones[side->arm], bones[side->forearm] + 12, was.forearm);
    point_in(bones[side->forearm], bones[side->hand] + 12, was.hand);
    point_in(bones[side->hand], bones[side->held] + 12, was.held);
    was.turns.upper = CoopTurn_Of(bones[side->shoulder]);
    was.turns.forearm = CoopTurn_Of(bones[side->forearm]);
    was.turns.hand = CoopTurn_Of(bones[side->hand]);
    was.turns.held = CoopTurn_Of(bones[side->held]);
    was.arm_on_shoulder = CoopTurn_Then(CoopTurn_Of(bones[side->arm]), CoopTurn_Back(was.turns.upper));
    return was;
}

/* the bones from the shoulder to the hand, with these turns */
static void hang(const Side *side, const Hung *was, const CoopArmTurns *turns, float bones[COOP_POSE_BONES][16]) {
    CoopTurn_Put(turns->upper, bones[side->shoulder]);
    point_of(bones[side->shoulder], was->arm, bones[side->arm] + 12);
    CoopTurn_Put(CoopTurn_Then(was->arm_on_shoulder, turns->upper), bones[side->arm]);
    point_of(bones[side->arm], was->forearm, bones[side->forearm] + 12);
    CoopTurn_Put(turns->forearm, bones[side->forearm]);
    point_of(bones[side->forearm], was->hand, bones[side->hand] + 12);
    CoopTurn_Put(turns->hand, bones[side->hand]);
}

static void turn_all(CoopArmTurns *turns, CoopTurn more) {
    turns->upper = CoopTurn_Then(turns->upper, more);
    turns->forearm = CoopTurn_Then(turns->forearm, more);
    turns->hand = CoopTurn_Then(turns->hand, more);
    turns->held = CoopTurn_Then(turns->held, more);
}

/* what is held, with its point `grip` in the palm */
static void put_held(const Side *side, CoopTurn turn, const float grip[3], float bones[COOP_POSE_BONES][16]) {
    float palm[3], off[3];
    int i;

    point_of(bones[side->hand], side->palm, palm);
    CoopTurn_Put(turn, bones[side->held]);
    CoopTurn_Apply(turn, grip, off);
    for (i = 0; i < 3; i++) {
        bones[side->held][12 + i] = palm[i] - off[i];
    }
}

/* where the palm is on what the right hand holds */
static void palm_on(const Side *side, float bones[COOP_POSE_BONES][16], float out[3]) {
    float palm[3];

    point_of(bones[side->hand], side->palm, palm);
    point_in(bones[RIGHT_HELD], palm, out);
}

static void mix3(const float a[3], const float b[3], float part, float out[3]) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = mix(a[i], b[i], part);
    }
}

/* ---- What a weapon does not go through --------------------------------------------------------------- */

typedef struct {
    int from, to; /* bones */
    float radius;
    float way[3]; /* the side of it the right hand's weapon goes by */
} Solid;

#define AHEAD {0.0f, 0.0f, -1.0f}
#define RIGHTWARDS {-1.0f, 0.0f, 0.0f}
static const Solid solids[] = {
    {WAIST, NECK, 14.0f, AHEAD},          {NECK, HEAD, 11.0f, RIGHTWARDS},     {RIGHT_THIGH, RIGHT_SHIN, 10.0f, AHEAD},
    {RIGHT_SHIN, RIGHT_FOOT, 7.0f, AHEAD}, {LEFT_THIGH, LEFT_SHIN, 10.0f, AHEAD}, {LEFT_SHIN, LEFT_FOOT, 7.0f, AHEAD},
};

static float smooth(float from, float to, float at) {
    float part = fminf(fmaxf((at - from) / (to - from), 0.0f), 1.0f);

    return part * part * (3.0f - 2.0f * part);
}

/* The nearest points of two lines' parts, a to b and c to d; returns how far apart they are */
static float nearest(const float a[3], const float b[3], const float c[3], const float d[3], float on_ab[3], float on_cd[3]) {
    float u[3], v[3], w[3], uu = 0.0f, vv = 0.0f, uv = 0.0f, uw = 0.0f, vw = 0.0f, s, t, whole;
    int i;

    for (i = 0; i < 3; i++) {
        u[i] = b[i] - a[i];
        v[i] = d[i] - c[i];
        w[i] = a[i] - c[i];
        uu += u[i] * u[i];
        vv += v[i] * v[i];
        uv += u[i] * v[i];
        uw += u[i] * w[i];
        vw += v[i] * w[i];
    }
    whole = uu * vv - uv * uv;
    s = whole > TINY ? fminf(fmaxf((uv * vw - vv * uw) / whole, 0.0f), 1.0f) : 0.0f;
    t = vv > TINY ? fminf(fmaxf((uv * s + vw) / vv, 0.0f), 1.0f) : 0.0f;
    s = uu > TINY ? fminf(fmaxf((uv * t - uw) / uu, 0.0f), 1.0f) : 0.0f;
    for (i = 0; i < 3; i++) {
        on_ab[i] = a[i] + s * u[i];
        on_cd[i] = c[i] + t * v[i];
    }
    return apart(on_ab, on_cd);
}

/* How far a blade has to go along a solid's way to clear it. Nothing when it is well on the other side, where it stays; what
   is between comes on by degrees, so that a blade that goes round the body never jumps */
static float to_clear(const Solid *solid, const float on_blade[3], const float on_body[3]) {
    float along = 0.0f, apart_all = 0.0f, aside, needed;
    int i;

    for (i = 0; i < 3; i++) {
        float way = on_blade[i] - on_body[i];
        along += way * solid->way[i];
        apart_all += way * way;
    }
    aside = fmaxf(0.0f, apart_all - along * along);
    needed = sqrtf(fmaxf(0.0f, solid->radius * solid->radius - aside)) - along;
    return fmaxf(0.0f, needed) * smooth(-0.8f, 0.2f, along / solid->radius);
}

/* A blade that would touch the body goes by it: the arm is held out further, turned about its shoulder */
static void keep_off_body(const Side *side, const Hung *was, const float tip[3], const float grip[3], float part, CoopArmTurns *turns,
                          float bones[COOP_POSE_BONES][16]) {
    size_t i;
    int k;

    for (i = 0; i < sizeof(solids) / sizeof(solids[0]); i++) {
        const Solid *solid = &solids[i];
        float end[3], on_blade[3], on_body[3], from[3], to[3], push, far;

        hang(side, was, turns, bones);
        put_held(side, turns->held, grip, bones);
        point_of(bones[side->held], tip, end);
        nearest(bones[side->held] + 12, end, bones[solid->from] + 12, bones[solid->to] + 12, on_blade, on_body);
        push = part * to_clear(solid, on_blade, on_body);
        for (k = 0; k < 3; k++) {
            from[k] = on_blade[k] - bones[side->shoulder][12 + k];
            to[k] = from[k] + push * solid->way[k];
        }
        far = smooth(10.0f, 30.0f, length_of(from)); /* (what is at the shoulder itself does not move with it) */
        if (push > 0.0f && unit(from) && unit(to)) {
            turn_all(turns, CoopTurn_Between(CoopTurn_None(), CoopTurn_FromTo(from, to), far));
        }
    }
}

/* A weapon longer than its arm is high would go into the ground: the arm stays as much higher, turned about its shoulder */
static void keep_off_ground(const Side *side, const Hung *was, const float tip[3], const float grip[3], CoopArmTurns *turns,
                            float bones[COOP_POSE_BONES][16]) {
    int tries;

    for (tries = 0; tries < 3; tries++) {
        float at[3], across[3], below, far;

        hang(side, was, turns, bones);
        put_held(side, turns->held, grip, bones);
        point_of(bones[side->held], tip, at);
        below = at[1] + GROUND_CLEAR;
        across[0] = at[2] - bones[side->shoulder][14];
        across[1] = 0.0f;
        across[2] = -(at[0] - bones[side->shoulder][12]);
        far = length_of(across);
        if (below <= 0.0f || far < 10.0f || !unit(across)) {
            return;
        }
        turn_all(turns, CoopTurn_About(across, fminf(below / far, 0.6f)));
    }
}

/* The side an elbow points to: where the joint's own hinge has it, and more so the more the arm is bent */
static void elbow_side(const CoopArmTurns *arm, float out[3]) {
    static const float along[3] = {0.0f, 1.0f, 0.0f}, behind[3] = {0.0f, 0.0f, 1.0f};
    float upper[3], forearm[3], hinge[3], bend;
    int i;

    CoopTurn_Apply(arm->upper, along, upper);
    CoopTurn_Apply(arm->forearm, along, forearm);
    CoopTurn_Apply(arm->upper, behind, hinge);
    bend = upper[0] * forearm[0] + upper[1] * forearm[1] + upper[2] * forearm[2];
    for (i = 0; i < 3; i++) {
        out[i] = ELBOW_HINGE * hinge[i] + bend * upper[i] - forearm[i];
    }
    unit(out);
}

/* the turn of a bone that lies along `along` with its back to `behind`, or as near to that as it can */
static CoopTurn lying(const float along[3], const float behind[3]) {
    float rows[16] = {0.0f}, off = along[0] * behind[0] + along[1] * behind[1] + along[2] * behind[2];
    int i;

    for (i = 0; i < 3; i++) {
        rows[4 + i] = along[i];
        rows[8 + i] = behind[i] - off * along[i];
    }
    unit(rows + 8);
    for (i = 0; i < 3; i++) {
        rows[i] = along[(i + 1) % 3] * rows[8 + (i + 2) % 3] - along[(i + 2) % 3] * rows[8 + (i + 1) % 3];
    }
    return CoopTurn_Of(rows);
}

/* what of a way is square to a line (a unit's length) */
static void square_to(const float line[3], const float way[3], float out[3]) {
    float along = way[0] * line[0] + way[1] * line[1] + way[2] * line[2];
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = way[i] - along * line[i];
    }
}

/* How an arm is bent: the side its elbow is on, and how far each bone is turned about its own length from lying square to that */
typedef struct {
    float elbow[3], upper_twist, forearm_twist;
} Bend;

static float twist_from(CoopTurn square, CoopTurn bone) {
    CoopTurn about = CoopTurn_Then(bone, CoopTurn_Back(square)); /* (about the bone's own y) */
    float angle = 2.0f * atan2f(about.y, about.w);

    return angle - 2.0f * PI * roundf(angle / (2.0f * PI));
}

static void square_arm(const float upper[3], const float forearm[3], const float elbow[3], CoopArmTurns *turns) {
    turns->upper = lying(upper, elbow);
    turns->forearm = CoopTurn_Then(turns->upper, CoopTurn_FromTo(upper, forearm));
}

static Bend bend_of(const CoopArmTurns *arm) {
    static const float along[3] = {0.0f, 1.0f, 0.0f};
    float upper[3], forearm[3];
    CoopArmTurns square;
    Bend bend;

    elbow_side(arm, bend.elbow);
    CoopTurn_Apply(arm->upper, along, upper);
    CoopTurn_Apply(arm->forearm, along, forearm);
    square_arm(upper, forearm, bend.elbow, &square);
    bend.upper_twist = twist_from(square.upper, arm->upper);
    bend.forearm_twist = twist_from(square.forearm, arm->forearm);
    return bend;
}

static Bend bend_between(const Bend *a, const Bend *b, float part) {
    Bend out;

    mix3(a->elbow, b->elbow, part, out.elbow);
    out.upper_twist = mix(a->upper_twist, b->upper_twist, part);
    out.forearm_twist = mix(a->forearm_twist, b->forearm_twist, part);
    return out;
}

/* Bends an arm so that its hand comes to `wrist`, or as near as it is long */
static void reach(const Side *side, const Hung *was, const float wrist[3], const Bend *bend, CoopArmTurns *turns, float bones[COOP_POSE_BONES][16]) {
    static const float own_length[3] = {0.0f, 1.0f, 0.0f};
    const float *shoulder = bones[side->shoulder] + 12, low[3] = {side->palm[0] > 0.0f ? -0.35f : 0.35f, 0.85f, 0.35f};
    float line[3], out[3], upper[3], lower[3], upper_length, lower_length, distance, along, aside, hanging[3], sure;
    int i;

    upper_length = apart(bones[side->forearm] + 12, shoulder);
    lower_length = apart(bones[side->hand] + 12, bones[side->forearm] + 12);
    for (i = 0; i < 3; i++) {
        line[i] = wrist[i] - shoulder[i];
    }
    distance = length_of(line);
    if (!unit(line)) {
        return;
    }
    square_to(line, bend->elbow, out);
    square_to(line, low, hanging);
    sure = fminf(1.0f, length_of(out));
    for (i = 0; i < 3; i++) { /* (an elbow that would point along the arm points nowhere: then it hangs) */
        out[i] += (1.0f - sure) * hanging[i];
    }
    if (!unit(out)) {
        return;
    }
    distance = fminf(distance, (upper_length + lower_length) * STRAIGHTEST);
    distance = fmaxf(distance, fabsf(upper_length - lower_length) + 2.0f);
    along = (upper_length * upper_length - lower_length * lower_length + distance * distance) / (2.0f * distance);
    aside = sqrtf(fmaxf(0.0f, upper_length * upper_length - along * along));
    for (i = 0; i < 3; i++) {
        upper[i] = line[i] * along + out[i] * aside;
        lower[i] = line[i] * distance - upper[i];
    }
    unit(upper);
    unit(lower);
    square_arm(upper, lower, out, turns);
    turns->upper = CoopTurn_Then(CoopTurn_About(own_length, bend->upper_twist), turns->upper);
    turns->forearm = CoopTurn_Then(CoopTurn_About(own_length, bend->forearm_twist), turns->forearm);
    hang(side, was, turns, bones);
}

/* Where the left wrist is with the hand this far (0 to 1) along the haft from its own place to the right hand's */
static void wrist_along(const float palm[3], float right_palm, float along, CoopTurn hand, float bones[COOP_POSE_BONES][16], float wrist[3]) {
    const float at[3] = {palm[0], palm[1], mix(palm[2], right_palm, along)};
    float in_hand[3];
    int i;

    point_of(bones[RIGHT_HELD], at, wrist);
    CoopTurn_Apply(hand, sides[COOP_ARM_LEFT].palm, in_hand);
    for (i = 0; i < 3; i++) {
        wrist[i] -= in_hand[i];
    }
}

/* A weapon whose grip the left arm cannot reach leans in the right hand, by no more than it has to, to bring it nearer */
static void lean_into_reach(const float wrist[3], float arm_length, float bones[COOP_POSE_BONES][16]) {
    const float *shoulder = bones[LEFT_SHOULDER] + 12;
    float palm[3], to_wrist[3], to_shoulder[3], axis[3], wrist_far, shoulder_far, now, wanted, grip[3];
    int i;

    point_of(bones[RIGHT_HAND], sides[COOP_ARM_RIGHT].palm, palm);
    point_in(bones[RIGHT_HELD], palm, grip);
    for (i = 0; i < 3; i++) {
        to_wrist[i] = wrist[i] - palm[i];
        to_shoulder[i] = shoulder[i] - palm[i];
    }
    wrist_far = length_of(to_wrist);
    shoulder_far = length_of(to_shoulder);
    if (wrist_far < 5.0f || shoulder_far < 5.0f) {
        return;
    }
    for (i = 0; i < 3; i++) {
        axis[i] = to_wrist[(i + 1) % 3] * to_shoulder[(i + 2) % 3] - to_wrist[(i + 2) % 3] * to_shoulder[(i + 1) % 3];
    }
    now = to_wrist[0] * to_shoulder[0] + to_wrist[1] * to_shoulder[1] + to_wrist[2] * to_shoulder[2];
    now = acosf(fminf(fmaxf(now / (wrist_far * shoulder_far), -1.0f), 1.0f));
    wanted = (wrist_far * wrist_far + shoulder_far * shoulder_far - arm_length * arm_length) / (2.0f * wrist_far * shoulder_far);
    wanted = acosf(fminf(fmaxf(wanted, -1.0f), 1.0f));
    if (now > wanted && unit(axis)) {
        put_held(&sides[COOP_ARM_RIGHT], CoopTurn_Then(CoopTurn_Of(bones[RIGHT_HELD]), CoopTurn_About(axis, fminf(now - wanted, HAFT_TILTS))), grip, bones);
    }
}

/* A hand that cannot reach its place on the haft slides along it until it can */
static void slide_into_reach(const float palm[3], float right_palm, float arm_length, CoopTurn hand, float bones[COOP_POSE_BONES][16], float wrist[3]) {
    const float *shoulder = bones[LEFT_SHOULDER] + 12;
    float from = 0.0f, to = 0.8f;
    int halvings;

    wrist_along(palm, right_palm, 0.0f, hand, bones, wrist);
    if (apart(wrist, shoulder) <= arm_length) {
        return;
    }
    for (halvings = 0; halvings < 8; halvings++) {
        float half = 0.5f * (from + to);
        wrist_along(palm, right_palm, half, hand, bones, wrist);
        if (apart(wrist, shoulder) > arm_length) {
            from = half;
        } else {
            to = half;
        }
    }
}

/* A shoulder comes forward after a hand a little out of its reach */
static void give_shoulder(const float wrist[3], float arm_length, float shoulder[3]) {
    float way[3] = {wrist[0] - shoulder[0], wrist[1] - shoulder[1], wrist[2] - shoulder[2]};
    float give = fminf(fmaxf(length_of(way) - arm_length, 0.0f), SHOULDER_GIVES);
    int i;

    if (unit(way)) {
        for (i = 0; i < 3; i++) {
            shoulder[i] += give * way[i];
        }
    }
}

/* the left hand on the right hand's weapon, lying on it as the motion has it */
static void take_hold(const Hung *was, const CoopSwingPose *pose, const float stance_palm[3], CoopTurn stance_held, float part,
                      float bones[COOP_POSE_BONES][16]) {
    const Side *left = &sides[COOP_ARM_LEFT];
    CoopArmTurns turns = was->turns;
    CoopTurn held = CoopTurn_Of(bones[RIGHT_HELD]), on_stance = CoopTurn_Then(was->turns.hand, CoopTurn_Back(stance_held));
    CoopTurn on = CoopTurn_Then(pose->arms[COOP_ARM_LEFT].hand, CoopTurn_Back(pose->arms[COOP_ARM_RIGHT].held)), lies;
    float palm[3], right_palm[3], wrist[3], arm_length;
    const Bend in_stance = bend_of(&was->turns), in_motion = bend_of(&pose->arms[COOP_ARM_LEFT]);
    const Bend bend = bend_between(&in_stance, &in_motion, part);

    lies = CoopTurn_Between(on_stance, on, part);
    turns.hand = CoopTurn_Then(lies, held);
    hang(left, was, &turns, bones);
    mix3(stance_palm, pose->palms[COOP_ARM_LEFT], part, palm);
    palm_on(&sides[COOP_ARM_RIGHT], bones, right_palm);
    arm_length = STRAIGHTEST * (apart(bones[left->shoulder] + 12, bones[left->forearm] + 12) + apart(bones[left->forearm] + 12, bones[left->hand] + 12));
    wrist_along(palm, right_palm[2], 0.0f, turns.hand, bones, wrist);
    lean_into_reach(wrist, arm_length + SHOULDER_GIVES, bones);
    turns.hand = CoopTurn_Then(lies, CoopTurn_Of(bones[RIGHT_HELD]));
    slide_into_reach(palm, right_palm[2], arm_length + SHOULDER_GIVES, turns.hand, bones, wrist);
    give_shoulder(wrist, arm_length, bones[left->shoulder] + 12);
    hang(left, was, &turns, bones);
    reach(left, was, wrist, &bend, &turns, bones);
    point_of(bones[left->hand], was->held, bones[left->held] + 12);
    CoopTurn_Put(CoopTurn_Then(CoopTurn_Then(was->turns.held, CoopTurn_Back(was->turns.hand)), turns.hand), bones[left->held]);
}

static const float bow_grip[3] = {-2.1f, 5.3f, -4.0f}, bow_string[3] = {-11.8f, -28.4f, -3.2f}; /* (in its own space, as is:) */
static const float arrow_rest[3] = {-2.1f, 5.3f, -10.0f}, arrow_nock[3] = {1.0f, 3.2f, 33.0f}; /* (in the arrow's) */

/* The bow bends until its string is this many times as far from the grip: its shape grows along the one way only */
static void bend_bow(float times, const float grip[3], float bow[16]) {
    float way[3] = {bow_string[0] - bow_grip[0], bow_string[1] - bow_grip[1], bow_string[2] - bow_grip[2]}, axis[3], off;
    int row, i;

    unit(way);
    off = (times - 1.0f) * (way[0] * grip[0] + way[1] * grip[1] + way[2] * grip[2]);
    for (i = 0; i < 3; i++) {
        axis[i] = way[0] * bow[i] + way[1] * bow[4 + i] + way[2] * bow[8 + i];
    }
    for (i = 0; i < 3; i++) {
        for (row = 0; row < 3; row++) {
            bow[row * 4 + i] += (times - 1.0f) * way[row] * axis[i];
        }
        bow[12 + i] -= off * axis[i]; /* (the grip stays in the hand) */
    }
}

/* The bow, which the left arm holds out: its string goes with the right hand while that has an arrow on it, and the arrow
   lies from the string over the left hand */
static void hold_bow(const Hung *was, const CoopSwingPose *pose, const float stance_grip[3], const float nock[3], float part,
                     float bones[COOP_POSE_BONES][16]) {
    static const float length[3] = {0.0f, 0.0f, 1.0f}, forward[3] = {0.0f, 0.0f, -1.0f};
    const Side *left = &sides[COOP_ARM_LEFT], *right = &sides[COOP_ARM_RIGHT];
    CoopArmTurns to = pose->arms[COOP_ARM_LEFT], turns;
    CoopTurn arrow = CoopTurn_Of(bones[right->held]);
    float grip[3], in_palm[3], hand[3], string[3], rest[3], points[3], far, string_far, on, drawn = STRING_AT_REST;
    int i;

    to.held = CoopTurn_Then(CoopTurn_About(length, BOW_TURNED), to.held);
    turns = CoopArmTurns_Raise(COOP_ARM_LEFT, &was->turns, &to, part);
    hang(left, was, &turns, bones);
    mix3(stance_grip, bow_grip, part, grip);
    put_held(left, turns.held, grip, bones);

    point_of(bones[left->hand], left->palm, in_palm);
    point_of(bones[right->hand], right->palm, hand);
    point_of(bones[left->held], bow_string, string);
    for (i = 0; i < 3; i++) {
        hand[i] -= in_palm[i];
        string[i] -= in_palm[i];
    }
    far = length_of(hand);
    string_far = length_of(string);
    if (unit(hand) && unit(string) && pose->arrow > 0.5f) {
        float together = hand[0] * string[0] + hand[1] * string[1] + hand[2] * string[2];
        on = part * smooth(0.2f, 0.8f, together);
        drawn = fminf(fmaxf(far * together / string_far, STRING_AT_REST), STRING_DRAWN);
        put_held(left, CoopTurn_Then(turns.held, CoopTurn_Between(CoopTurn_None(), CoopTurn_FromTo(string, hand), on)), grip, bones);
        point_of(bones[left->held], arrow_rest, rest);
        point_of(bones[right->hand], right->palm, hand);
        CoopTurn_Apply(arrow, forward, points);
        for (i = 0; i < 3; i++) {
            rest[i] -= hand[i] + 40.0f * string[i]; /* (and on past the bow, or two hands close together would point it anywhere) */
        }
        if (unit(rest)) {
            arrow = CoopTurn_Then(arrow, CoopTurn_Between(CoopTurn_None(), CoopTurn_FromTo(points, rest), on));
            put_held(right, arrow, nock, bones);
        }
    }
    bend_bow(mix(1.0f, drawn, part), grip, bones[left->held]);
}

static const float butt[3] = {0.0f, -32.0f, -10.0f}; /* a crossbow's, in its own space */
static const float butt_on_body[3] = {2.0f, 9.0f, -9.0f}; /* and where it is put, from the shoulder */

/* A crossbow is aimed from the shoulder (the first person's motion holds it low, out of its view's way) */
static void shoulder_crossbow(const Hung *was, const float grip[3], float part, CoopArmTurns *turns, float bones[COOP_POSE_BONES][16]) {
    const Side *right = &sides[COOP_ARM_RIGHT];
    const Bend bend = bend_of(turns);
    CoopArmTurns raised = *turns;
    float at[3], wrist[3];
    int i;

    point_of(bones[right->held], butt, at);
    for (i = 0; i < 3; i++) {
        wrist[i] = bones[right->hand][12 + i] + part * (bones[right->shoulder][12 + i] + butt_on_body[i] - at[i]);
    }
    reach(right, was, wrist, &bend, &raised, bones);
    *turns = CoopArmTurns_Between(turns, &raised, fminf(1.0f, 4.0f * part)); /* (an arm that hangs straight is not touched) */
    hang(right, was, turns, bones);
    put_held(right, turns->held, grip, bones);
}

/* the pose with its arms turned up after the look */
static CoopSwingPose looking(const CoopSwingPose *pose, float look) {
    static const float across[3] = {1.0f, 0.0f, 0.0f};
    CoopSwingPose out = *pose;
    int side;

    for (side = 0; side < COOP_ARMS; side++) {
        turn_all(&out.arms[side], CoopTurn_About(across, -look * pose->body.looks));
    }
    return out;
}

void CoopArms_Place(const CoopSwing *swing, const CoopSwingPose *level, float look, float part, float bones[COOP_POSE_BONES][16]) {
    const Side *right = &sides[COOP_ARM_RIGHT];
    const Hung was_right = hung(right, bones), was_left = hung(&sides[COOP_ARM_LEFT], bones);
    const CoopSwingPose turned = looking(level, look), *pose = &turned;
    float weight = pose->weight * part, stance_grip[3], stance_left[3], left_palm[3], bow_in_stance[3], grip[3];
    CoopArmTurns turns = CoopArmTurns_Raise(COOP_ARM_RIGHT, &was_right.turns, &pose->arms[COOP_ARM_RIGHT], weight);

    palm_on(right, bones, stance_grip);
    palm_on(&sides[COOP_ARM_LEFT], bones, stance_left);
    point_of(bones[LEFT_HAND], sides[COOP_ARM_LEFT].palm, left_palm);
    point_in(bones[LEFT_HELD], left_palm, bow_in_stance);
    mix3(stance_grip, swing->grip == COOP_GRIP_BOW ? arrow_nock : pose->palms[COOP_ARM_RIGHT], weight, grip);
    if (swing->tip[2] < -SHORTEST_BLADE) {
        keep_off_body(right, &was_right, swing->tip, grip, fminf(1.0f, 3.0f * weight), &turns, bones);
    }
    keep_off_ground(right, &was_right, swing->tip, grip, &turns, bones);
    hang(right, &was_right, &turns, bones);
    put_held(right, turns.held, grip, bones);
    switch (swing->grip) {
    case COOP_GRIP_ONE_HAND:
        break;
    case COOP_GRIP_TWO_HANDS:
        take_hold(&was_left, pose, stance_left, was_right.turns.held, weight, bones);
        break;
    case COOP_GRIP_CROSSBOW:
        shoulder_crossbow(&was_right, grip, weight, &turns, bones);
        take_hold(&was_left, pose, stance_left, was_right.turns.held, 0.0f, bones); /* (held under its stock all along, as in the stance) */
        break;
    case COOP_GRIP_BOW:
        hold_bow(&was_left, pose, bow_in_stance, grip, weight, bones);
        break;
    }
    if (pose->arrow < 0.5f && swing->grip == COOP_GRIP_BOW) {
        memset(bones[RIGHT_HELD], 0, 12 * sizeof(float)); /* (the arrow has flown; a part of no size is not drawn) */
    }
}
