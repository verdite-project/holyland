/* coop_gait.c: PC-only. (game/coop_gait.h) */
#include <math.h>
#include <string.h>

#include "coop_gait.h"

#define PI 3.14159265f
#define TRAVEL_MOST 60.0f        /* in a frame: four times a run */
#define STRIDE_BEGINS 14.0f      /* a second */
#define STRIDE_ENDS 8.0f
/* People go faster by longer strides, hardly by quicker ones: a stroll is 100 steps a minute, a sprinter's 190. For a
   leg as long as the figure's the game's walk (257 a second) is a jog and its run (411) a fast run */
#define STRIDES_MOST 1.62f       /* a second, of both feet */
#define STRIDES_SPEED 125.0f
#define LANE 7.5f                /* each foot's line is this far from the middle, across the way it goes */
#define STEP_ASIDE_MOST 9.0f     /* a foot comes down this far off its line at most, when the hips are not yet round */
#define FEET_APART 12.0f         /* less than this, and a foot passes through the other leg */
/* Legs stride ahead or back, not aside: to go aside at the game's speeds a person turns the hips that way and looks
   over the shoulder. A little is left to the legs, which cross by as much as a bend makes them */
#define HIPS_FOLLOW 0.87f
#define HIPS_TURN_MOST 1.5f
#define HIPS_TURN_RATE 15.0f     /* radians a second, of the spring that turns them */
#define HIPS_TURN_SPEED 8.0f     /* radians a second at most */
#define PIVOT_SPEED 9.0f         /* radians a second, of a foot that turns on its ball */
#define FOOT_TWIST_MOST 0.6f     /* against the hips: more, and a foot on the ground turns on its ball */
#define LAND_AHEAD 0.42f         /* of the way a foot is on the ground for, how much lies ahead of the hips */
#define LAND_BEHIND 0.5f         /* and behind them, going back */
#define SETTLE_SECONDS 0.24f     /* a step on the spot */
#define SETTLE_DISTANCE 5.0f     /* a standing foot further from its place than this steps back to it */
#define SETTLE_TURN 0.45f
#define ACROSS_MOST 26.0f        /* a standing foot this far off its line is due to step */
#define CATCH_UP 40.0f           /* how soon a step is brought forward for that, in parts of it a second */
#define CATCH_UP_MOST 3.0f       /* and never quicker than this many of its own steps on top */
#define STRAY_MOST 140.0f        /* a foot left further behind than this is put down afresh */
#define REACH_ACROSS 70.0f       /* and seen no further off than this: dragged, when it starts off at a run */
#define GROUND_MOST 30.0f        /* how far above or below the body the ground under a foot is taken to be */
#define FALL_SPEED 250.0f        /* faster down or up than this is no slope */
#define FOOT_LENGTH 17.0f        /* ankle to the ball it rolls over */

/* 0 before from, 1 after to, smooth between */
static float ramp(float t, float from, float to) {
    float x = (t - from) / (to - from);
    x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    return x * x * (3.0f - 2.0f * x);
}

static float mix(float a, float b, float part) {
    return a + (b - a) * part;
}

static float held(float v, float most) {
    return fmaxf(-most, fminf(most, v));
}

static float wrapped(float angle) {
    return remainderf(angle, 2.0f * PI);
}

static float eased(float seconds, float settle_seconds) {
    return 1.0f - expf(-seconds / settle_seconds);
}

static void to_world(float facing, const float v[3], float out[3]) {
    float s = sinf(facing), c = cosf(facing);
    out[0] = v[0] * c + v[2] * s;
    out[1] = v[1];
    out[2] = v[2] * c - v[0] * s;
}

static void to_figure(float facing, const float v[3], float out[3]) {
    to_world(-facing, v, out);
}

/* ---- What a speed is walked like ---- */

CoopStride CoopGait_Stride(const CoopGait *gait) {
    CoopStride stride;
    float v[3], v_hips[3], back;

    to_figure(gait->facing, gait->velocity, v);
    stride.speed = sqrtf(v[0] * v[0] + v[2] * v[2]);
    stride.pace = ramp(gait->lasting_speed, STRIDE_ENDS, 40.0f);
    to_figure(gait->hips_turn, v, v_hips);
    stride.ahead = stride.speed > 1.0f ? -v_hips[2] / stride.speed : 0.0f;
    stride.aside = stride.speed > 1.0f ? v_hips[0] / stride.speed : 0.0f;
    /* sideways and backwards it takes shorter, quicker steps */
    back = fmaxf(0.0f, -stride.ahead);
    /* no one does half of each for long: a walk, and from where a person breaks into one, a run */
    stride.run = ramp(gait->usual_speed, 140.0f, 225.0f) * (1.0f - 0.2f * back);
    stride.hurry = ramp(gait->usual_speed, 200.0f, 420.0f);
    stride.cycle_seconds = (1.0f - 0.15f * fabsf(stride.aside)) * (1.0f - 0.2f * back) /
                           (STRIDES_MOST * (1.0f - expf(-fmaxf(gait->lasting_speed, 30.0f) / STRIDES_SPEED)));
    stride.ground_part = mix(0.6f, mix(0.42f, 0.3f, stride.hurry), stride.run);
    return stride;
}

static float land_ahead(const CoopStride *stride) {
    return mix(LAND_AHEAD, LAND_BEHIND, fmaxf(0.0f, -stride->ahead));
}

static float foot_phase(const CoopGait *gait, int foot) {
    float phase = gait->phase + (foot == COOP_FOOT_LEFT ? 0.5f : 0.0f);
    return phase >= 1.0f ? phase - 1.0f : phase;
}

/* ---- Where the feet belong ---- */

static CoopFootHome on_ground(const CoopFootHome *stance) {
    CoopFootHome home = *stance;
    home.ankle[1] = 0.0f;
    return home;
}

/* under a figure going like this: the stance's own place, or side by side and pointing where it goes */
static CoopFootHome home_of(const CoopFootHome *stance, int foot, const CoopStride *stride, float hips_turn) {
    float side = foot == COOP_FOOT_RIGHT ? -1.0f : 1.0f;
    float out = side * LANE / fmaxf(0.45f, fabsf(stride->ahead)); /* (the lanes are as far apart when it goes a little aslant) */
    const float beside[3] = {out, 0.0f, 2.0f};
    CoopFootHome home = on_ground(stance);
    float turned[3];

    to_world(hips_turn, beside, turned);
    home.ankle[0] = mix(stance->ankle[0], turned[0], stride->pace);
    home.ankle[2] = mix(stance->ankle[2], turned[2], stride->pace);
    home.yaw = mix(stance->yaw, hips_turn - side * 0.08f, stride->pace);
    return home;
}

static void place_at_home(CoopFoot *foot, const CoopFootHome *home, float facing) {
    memset(foot, 0, sizeof(*foot));
    to_world(facing, home->ankle, foot->place);
    foot->yaw = facing + home->yaw;
}

/* Where a foot comes down: there in air_seconds, and then so far before its home that the body is over it in
   ahead_seconds. While the hips are not yet round to a new way it steps short rather than across the other leg */
static void landing(const CoopGait *gait, int foot, const CoopFootHome *home, float air_seconds, float ahead_seconds, float to[3]) {
    const CoopFoot *other = &gait->feet[foot == COOP_FOOT_RIGHT ? COOP_FOOT_LEFT : COOP_FOOT_RIGHT];
    float way = gait->facing + gait->hips_turn, side = foot == COOP_FOOT_RIGHT ? -1.0f : 1.0f;
    const float across[2] = {side * cosf(way), -side * sinf(way)};
    float x, z, push, aside = (gait->velocity[0] * across[0] + gait->velocity[2] * across[1]) * ahead_seconds;
    int i;

    to_world(gait->facing, home->ankle, to);
    for (i = 0; i < 3; i++) {
        to[i] += gait->velocity[i] * (air_seconds + ahead_seconds);
    }
    to[1] = held(to[1], GROUND_MOST);
    push = held(aside, STEP_ASIDE_MOST) - aside;
    to[0] += across[0] * push;
    to[2] += across[1] * push;
    if (!other->lifted) { /* beside the other foot, not on it or across it */
        x = to[0] - other->place[0];
        z = to[2] - other->place[2];
        push = fmaxf(0.0f, FEET_APART - (x * across[0] + z * across[1])) * (1.0f - ramp(fabsf(x * across[1] - z * across[0]), 8.0f, 24.0f));
        to[0] += across[0] * push;
        to[2] += across[1] * push;
    }
}

static void lift(CoopFoot *foot) {
    memcpy(foot->from, foot->place, sizeof(foot->from));
    foot->from_yaw = foot->yaw;
    foot->swing = 0.0f;
    foot->lifted = 1;
}

/* A lifted foot on its way */
static void carry(CoopGait *gait, int n, const CoopFootHome *home, float swing, float air_seconds, float ahead_seconds) {
    CoopFoot *foot = &gait->feet[n];
    float to[3], part = ramp(swing, 0.0f, 1.0f);
    int i;

    landing(gait, n, home, air_seconds, ahead_seconds, to);
    for (i = 0; i < 3; i++) {
        foot->place[i] = mix(foot->from[i], to[i], part);
    }
    foot->yaw = foot->from_yaw + wrapped(gait->facing + home->yaw - foot->from_yaw) * part;
    foot->swing = swing;
}

/* ---- Going ---- */

/* The foot further behind goes first, or the one already in the air goes on */
static void begin_striding(CoopGait *gait, const CoopStride *stride) {
    const float *v = gait->velocity;
    float behind[COOP_FEET], phase;
    int i, first;

    for (i = 0; i < COOP_FEET; i++) {
        behind[i] = -(gait->feet[i].place[0] * v[0] + gait->feet[i].place[2] * v[2]);
    }
    first = behind[COOP_FOOT_LEFT] > behind[COOP_FOOT_RIGHT] ? COOP_FOOT_LEFT : COOP_FOOT_RIGHT;
    if (gait->feet[COOP_FOOT_RIGHT].lifted != gait->feet[COOP_FOOT_LEFT].lifted) {
        first = gait->feet[COOP_FOOT_LEFT].lifted ? COOP_FOOT_LEFT : COOP_FOOT_RIGHT;
    }
    phase = stride->ground_part + (1.0f - stride->ground_part) * (gait->feet[first].lifted ? gait->feet[first].swing : 0.0f);
    phase += first == COOP_FOOT_LEFT ? 0.5f : 0.0f;
    gait->phase = phase - floorf(phase);
    gait->striding = 1;
}

/* How far through its time on the ground a standing foot is, by where it is: 0 as it comes down, 1 as it leaves. One that
   a change of way has left behind the figure, or off to its side, is done */
static float ground_done(const CoopGait *gait, const CoopFoot *foot, const CoopFootHome *home, const CoopStride *stride, float ground_seconds) {
    float at[3], x, z, along, across, way = stride->speed * ground_seconds;
    const float *v = gait->velocity;

    to_world(gait->facing, home->ankle, at);
    x = foot->place[0] - at[0];
    z = foot->place[2] - at[2];
    along = (x * v[0] + z * v[2]) / stride->speed;
    across = fabsf(x * v[2] - z * v[0]) / stride->speed;
    return fmaxf(land_ahead(stride) - along / fmaxf(way, 20.0f), across / ACROSS_MOST);
}

/* The step is as far on as the foot that stands the longest shows, and hurries when that is overdue; never back */
static float catch_up(const CoopGait *gait, const CoopFootHome homes[COOP_FEET], const CoopStride *stride, float ground_seconds) {
    float late = 0.0f;
    int i;

    for (i = 0; i < COOP_FEET; i++) {
        CoopFootHome home = home_of(&homes[i], i, stride, gait->hips_turn);
        float phase = foot_phase(gait, i), done;
        if (!gait->feet[i].lifted && phase < stride->ground_part) {
            done = fminf(1.8f, ground_done(gait, &gait->feet[i], &home, stride, ground_seconds));
            late = fmaxf(late, done * stride->ground_part - phase);
        }
    }
    return late < 0.04f ? 0.0f : late - 0.04f; /* (a speed that wavers is not followed) */
}

static void stride_on(CoopGait *gait, const CoopFootHome homes[COOP_FEET], const CoopStride *stride, float seconds) {
    float ground = stride->ground_part, ground_seconds = stride->cycle_seconds * ground, air_seconds = stride->cycle_seconds - ground_seconds;
    int i;

    gait->phase += seconds / stride->cycle_seconds;
    gait->phase += fminf(catch_up(gait, homes, stride, ground_seconds) * eased(seconds, 1.0f / CATCH_UP),
                         CATCH_UP_MOST * seconds / stride->cycle_seconds);
    gait->phase -= floorf(gait->phase);
    for (i = 0; i < COOP_FEET; i++) {
        CoopFoot *foot = &gait->feet[i];
        CoopFootHome home = home_of(&homes[i], i, stride, gait->hips_turn);
        float phase = foot_phase(gait, i);

        if (phase >= ground) {
            float swing = (phase - ground) / (1.0f - ground);
            swing = fmaxf(swing, foot->lifted ? foot->swing : 0.0f); /* (the speed moves the moment of lifting a little) */
            if (!foot->lifted) {
                lift(foot);
            }
            carry(gait, i, &home, swing, (1.0f - swing) * air_seconds, land_ahead(stride) * ground_seconds);
        } else if (foot->lifted) { /* down, and it has been for the first of this phase */
            carry(gait, i, &home, 1.0f, -phase * stride->cycle_seconds, land_ahead(stride) * ground_seconds);
            foot->lifted = 0;
        } else if (hypotf(foot->place[0], foot->place[2]) > STRAY_MOST) {
            place_at_home(foot, &home, gait->facing);
        }
    }
}

/* Standing: a foot in the air comes down, then one at a time those out of their place step back to it */
static void settle(CoopGait *gait, const CoopFootHome homes[COOP_FEET], float seconds) {
    float worst = 1.0f;
    int i, next = -1, lifted = 0;

    gait->striding = 0;
    for (i = 0; i < COOP_FEET; i++) {
        CoopFoot *foot = &gait->feet[i];
        CoopFootHome home = on_ground(&homes[i]);
        float at[3], off;

        if (foot->lifted) {
            lifted = 1;
            carry(gait, i, &home, fminf(1.0f, foot->swing + seconds / SETTLE_SECONDS), 0.0f, 0.0f);
            foot->lifted = foot->swing < 1.0f;
            continue;
        }
        to_world(gait->facing, home.ankle, at);
        off = fmaxf(hypotf(foot->place[0] - at[0], foot->place[2] - at[2]) / SETTLE_DISTANCE,
                    fabsf(wrapped(foot->yaw - gait->facing - home.yaw)) / SETTLE_TURN);
        if (off > worst) {
            worst = off;
            next = i;
        }
        foot->place[1] -= foot->place[1] * eased(seconds, 0.15f); /* (what it stands on is taken to be level) */
    }
    if (next >= 0 && !lifted) {
        lift(&gait->feet[next]);
    }
}

/* A weight on a spring that does not swing past */
static void turn_hips_to(CoopGait *gait, float way, float seconds) {
    enum { PARTS = 4 }; /* (a frame is long for it) */
    float part = seconds / (float)PARTS;
    int i;

    for (i = 0; i < PARTS; i++) {
        gait->hips_turn_speed += ((way - gait->hips_turn) * HIPS_TURN_RATE - 2.0f * gait->hips_turn_speed) * HIPS_TURN_RATE * part;
        gait->hips_turn_speed = held(gait->hips_turn_speed, HIPS_TURN_SPEED);
        gait->hips_turn += gait->hips_turn_speed * part;
    }
}

/* The hips turn to where it goes under a head that looks ahead, so that its legs pass each other whichever way that is;
   going back, they turn to where it comes from */
static void turn_hips(CoopGait *gait, float seconds) {
    float v[3], speed, way;

    to_figure(gait->facing, gait->velocity, v);
    speed = hypotf(v[0], v[2]);
    if (speed > STRIDE_ENDS) {
        float ahead = -v[2] / speed;
        gait->backing = ahead < (gait->backing ? -0.45f : -0.6f); /* (straight aside is ahead: no one backs to the side) */
    }
    way = gait->backing ? atan2f(v[0], v[2]) : atan2f(-v[0], -v[2]);
    way = held(HIPS_FOLLOW * way, HIPS_TURN_MOST) * ramp(speed, STRIDE_ENDS, 40.0f);
    turn_hips_to(gait, way, seconds);
}

/* A standing foot goes round on its ball when the hips have turned further than a leg twists */
static void pivot_feet(CoopGait *gait, float seconds) {
    float hips = gait->facing + gait->hips_turn;
    int i;

    for (i = 0; i < COOP_FEET; i++) {
        CoopFoot *foot = &gait->feet[i];
        float twist = wrapped(foot->yaw - hips);
        if (!foot->lifted) {
            foot->yaw += held(held(twist, FOOT_TWIST_MOST) - twist, PIVOT_SPEED * seconds);
        }
    }
}

/* (setting off and stopping it knows at once; what comes and goes within a step or two it does not heed) */
static void note_speed(CoopGait *gait, float seconds) {
    float off = hypotf(gait->velocity[0], gait->velocity[2]) - gait->usual_speed;
    gait->usual_speed += off * eased(seconds, mix(0.25f, 0.03f, ramp(fabsf(off), 50.0f, 110.0f)));
    off = hypotf(gait->velocity[0], gait->velocity[2]) - gait->lasting_speed;
    gait->lasting_speed += off > 0.0f ? off : off * eased(seconds, 0.12f);
}

/* Ahead: the heel rises before the foot leaves the ground, and the toes before it comes down */
static float pitch_ahead(const CoopFoot *foot, float on_ground) {
    if (foot->lifted) {
        return mix(0.75f, -0.3f, ramp(foot->swing, 0.0f, 0.85f));
    }
    return -0.3f * (1.0f - ramp(on_ground, 0.0f, 0.2f)) + 0.75f * ramp(on_ground, 0.5f, 1.0f);
}

/* Back: it comes down on the toes, the heel after them, and leaves by the heel */
static float pitch_back(const CoopFoot *foot, float on_ground) {
    if (foot->lifted) {
        return mix(-0.2f, 0.55f, ramp(foot->swing, 0.1f, 0.9f));
    }
    return 0.55f * (1.0f - ramp(on_ground, 0.0f, 0.4f)) - 0.2f * ramp(on_ground, 0.75f, 1.0f);
}

static float pitch_of(const CoopFoot *foot, float phase, const CoopStride *stride) {
    float on_ground = phase / stride->ground_part;
    float roll = stride->ahead > 0.0f ? pitch_ahead(foot, on_ground) : pitch_back(foot, on_ground);

    return roll * stride->pace * fabsf(stride->ahead);
}

/* (stopping, the feet come flat) */
static void roll_feet(CoopGait *gait, const CoopStride *stride, float seconds) {
    int i;

    for (i = 0; i < COOP_FEET; i++) {
        CoopFoot *foot = &gait->feet[i];
        foot->pitch = gait->striding ? pitch_of(foot, foot_phase(gait, i), stride) : foot->pitch * (1.0f - eased(seconds, 0.06f));
    }
}

static int walkable(const float travel[3]) {
    return fabsf(travel[0]) < TRAVEL_MOST && fabsf(travel[1]) < TRAVEL_MOST && fabsf(travel[2]) < TRAVEL_MOST; /* (not a NaN) */
}

static void stand_afresh(CoopGait *gait, const CoopFootHome homes[COOP_FEET], float facing) {
    int i;

    memset(gait, 0, sizeof(*gait));
    gait->facing = facing;
    gait->placed = 1;
    for (i = 0; i < COOP_FEET; i++) {
        CoopFootHome home = on_ground(&homes[i]);
        place_at_home(&gait->feet[i], &home, facing);
    }
}

void CoopGait_Step(CoopGait *gait, const CoopFootHome homes[COOP_FEET], const float travel[3], float facing, float seconds) {
    CoopStride stride;
    int i, axis;

    if (!gait->placed || !walkable(travel)) {
        stand_afresh(gait, homes, facing);
        return;
    }
    gait->facing = facing;
    for (axis = 0; axis < 3; axis++) {
        float now = travel[axis] / seconds;
        if (axis == 1 && fabsf(now) > FALL_SPEED) {
            now = 0.0f;
        }
        gait->velocity[axis] += (now - gait->velocity[axis]) * eased(seconds, axis == 1 ? 0.15f : 0.08f);
        for (i = 0; i < COOP_FEET; i++) {
            gait->feet[i].place[axis] -= travel[axis];
            gait->feet[i].from[axis] -= travel[axis];
        }
    }
    for (i = 0; i < COOP_FEET; i++) {
        gait->feet[i].place[1] = held(gait->feet[i].place[1], GROUND_MOST);
        gait->feet[i].from[1] = held(gait->feet[i].from[1], GROUND_MOST);
    }
    note_speed(gait, seconds);
    turn_hips(gait, seconds);
    stride = CoopGait_Stride(gait);
    gait->upright += (stride.pace - gait->upright) * eased(seconds, stride.pace > gait->upright ? 0.12f : 0.3f);
    if (!gait->striding && stride.speed > STRIDE_BEGINS) {
        begin_striding(gait, &stride);
    }
    if (gait->striding && stride.speed > STRIDE_ENDS) {
        stride_on(gait, homes, &stride, seconds);
        pivot_feet(gait, seconds);
    } else {
        settle(gait, homes, seconds);
    }
    roll_feet(gait, &stride, seconds);
}

/* ---- Seen ---- */

/* A foot in the air goes round the one on the ground, on its own side (from a stance's feet, or round a corner) */
static void keep_apart(const CoopGait *gait, CoopGaitPose *pose) {
    float across[3] = {cosf(gait->hips_turn), 0.0f, -sinf(gait->hips_turn)};
    float *right = pose->ankle[COOP_FOOT_RIGHT], *left = pose->ankle[COOP_FOOT_LEFT];
    float x = left[0] - right[0], z = left[2] - right[2];
    float apart = x * across[0] + z * across[2], along = x * across[2] - z * across[0];
    float push = fmaxf(0.0f, FEET_APART - apart) * (1.0f - ramp(fabsf(along), 8.0f, 24.0f));

    if (gait->feet[COOP_FOOT_RIGHT].lifted) {
        right[0] -= across[0] * push;
        right[2] -= across[2] * push;
    } else if (gait->feet[COOP_FOOT_LEFT].lifted) {
        left[0] += across[0] * push;
        left[2] += across[2] * push;
    }
}

/* Going back is going ahead the other way about: the foot leaves low, and comes up as it passes behind */
static float lift_height(float swing, const CoopStride *stride) {
    float back = fmaxf(0.0f, -stride->ahead);
    float highest = 6.0f + 5.0f * stride->pace + (8.0f + 8.0f * stride->hurry) * stride->run;

    return highest * (1.0f - 0.25f * back) * sinf(PI * powf(swing, 1.0f + 0.5f * back));
}

void CoopGait_RollFoot(float height, float pitch, float yaw, float ankle[3]) {
    /* over the ball of the foot the ankle goes up and forwards */
    float roll = fmaxf(0.0f, pitch), ahead = FOOT_LENGTH * (1.0f - cosf(roll)) + height * sinf(roll);

    ankle[0] -= sinf(yaw) * ahead;
    ankle[1] -= FOOT_LENGTH * sinf(roll) - height * (1.0f - cosf(roll));
    ankle[2] -= cosf(yaw) * ahead;
}

static void pose_foot(const CoopGait *gait, const CoopFootHome *stance, int i, const CoopStride *stride, CoopGaitPose *pose) {
    const CoopFoot *foot = &gait->feet[i];
    float ground = stance->ankle[1], yaw = wrapped(foot->yaw - gait->facing), off = hypotf(foot->place[0], foot->place[2]);

    to_figure(gait->facing, foot->place, pose->ankle[i]);
    if (off > REACH_ACROSS) {
        pose->ankle[i][0] *= REACH_ACROSS / off;
        pose->ankle[i][2] *= REACH_ACROSS / off;
    }
    pose->ankle[i][1] += ground;
    if (foot->lifted) {
        pose->ankle[i][1] -= lift_height(foot->swing, stride);
    }
    CoopGait_RollFoot(-ground, foot->pitch, yaw, pose->ankle[i]);
    pose->foot_yaw[i] = yaw;
    pose->foot_pitch[i] = foot->pitch;
}

void CoopGait_Pose(const CoopGait *gait, const CoopFootHome homes[COOP_FEET], CoopGaitPose *pose) {
    CoopStride stride = CoopGait_Stride(gait);
    int i;

    memset(pose, 0, sizeof(*pose));
    for (i = 0; i < COOP_FEET; i++) {
        pose_foot(gait, &homes[i], i, &stride, pose);
    }
    keep_apart(gait, pose);
    pose->pace = stride.pace;
    pose->upright = gait->upright;
    pose->hips_turn = gait->hips_turn;
}
