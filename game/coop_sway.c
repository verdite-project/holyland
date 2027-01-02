/* coop_sway.c: PC-only. (game/coop_sway.h) */
#include <math.h>
#include <string.h>

#include "coop_sway.h"

#define PI 3.14159265f
#define ACCELERATION_MOST 1500.0f /* the figure's lengths a second, each second */
#define TURN_MOST 5.0f            /* radians a second */
#define IDLE_ROUND 1000.0f
#define FOLLOW_SECONDS 0.12f
#define FELT_SECONDS 0.16f        /* a change of speed shorter than this is not leaned into */

static float held(float v, float most) {
    return fmaxf(-most, fminf(most, v));
}

static float mix(float a, float b, float part) {
    return a + (b - a) * part;
}

/* Towards rest: `rate` in radians a second, `damping` 1 for no swinging past */
static void spring_on(CoopSpring *spring, float rest, float rate, float damping, float seconds) {
    enum { PARTS = 4 }; /* (a frame is long for the stiffest) */
    float part = seconds / (float)PARTS;
    int i;

    for (i = 0; i < PARTS; i++) {
        spring->speed += ((rest - spring->at) * rate * rate - 2.0f * damping * rate * spring->speed) * part;
        spring->at += spring->speed * part;
    }
}

/* (the length of a step is the legs' to know) */
static void follow_stride(CoopStride *stride, const CoopStride *now, float part) {
    stride->speed += (now->speed - stride->speed) * part;
    stride->pace += (now->pace - stride->pace) * part;
    stride->run += (now->run - stride->run) * part;
    stride->hurry += (now->hurry - stride->hurry) * part;
    stride->ahead += (now->ahead * now->pace - stride->ahead) * part;
    stride->aside += (now->aside * now->pace - stride->aside) * part;
    stride->cycle_seconds = now->cycle_seconds;
    stride->ground_part = now->ground_part;
}

void CoopSway_Step(CoopSway *sway, const CoopGait *gait, float seconds) {
    const CoopStride stride = CoopGait_Stride(gait);
    const float *v = gait->velocity;
    float turned, bend[2];
    int i;

    if (!sway->begun) {
        memcpy(sway->velocity, gait->velocity, sizeof(sway->velocity));
        sway->facing = gait->facing;
        sway->begun = 1;
    }
    turned = held(remainderf(gait->facing - sway->facing, 2.0f * PI) / seconds, TURN_MOST);
    sway->facing = gait->facing;
    bend[0] = turned * v[2]; /* what a bend run round at this speed gains it, to the inside */
    bend[1] = -turned * v[0];
    /* into what it speeds up towards, back against a stop; into a bend as it is run round. None swings past: a body that
       does looks as if it kept its balance with trouble */
    for (i = 0; i < 2; i++) {
        float gained = (v[i * 2] - sway->velocity[i * 2]) / FELT_SECONDS;
        spring_on(&sway->lean[i], 0.00013f * held(gained, ACCELERATION_MOST) + 0.0002f * bend[i], 9.0f, 1.0f, seconds);
    }
    for (i = 0; i < 3; i++) {
        sway->velocity[i] += (v[i] - sway->velocity[i]) * (1.0f - expf(-seconds / FELT_SECONDS));
    }
    follow_stride(&sway->stride, &stride, 1.0f - expf(-seconds / FOLLOW_SECONDS));
    spring_on(&sway->trail, -0.07f * turned, 11.0f, 1.0f, seconds);
    sway->idle_seconds = fmodf(sway->idle_seconds + seconds, IDLE_ROUND);
}

typedef struct {
    float ahead, aside; /* of the hips, aside to their left */
} Lean;

static Lean lean_of(const CoopSway *sway, const CoopGait *gait) {
    float way = gait->facing + gait->hips_turn, s = sinf(way), c = cosf(way), x = sway->lean[0].at, z = sway->lean[1].at;

    return (Lean){-(x * s + z * c), x * c - z * s};
}

/* ---- Walking ---------------------------------------------------------------------------------------- */

static void swing_arm(Lean lean, const CoopStride *stride, float way, int side, CoopSwayPose *pose) {
    /* an arm goes with the other side's foot; 1 is furthest forwards. The elbow and the wrist are late, as a rope's end is */
    float out = side == COOP_FOOT_RIGHT ? 1.0f : -1.0f, foot = side == COOP_FOOT_RIGHT ? PI : 0.0f;
    float pace = stride->pace, run = stride->run;
    /* (going back, the foot furthest on its way is the one behind: the arms swing the other way about, and less) */
    float going = stride->ahead > 0.0f ? stride->ahead : 0.6f * stride->ahead, bent = pace * mix(0.5f, 1.0f, fabsf(stride->ahead));
    float upper = cosf(way - foot - 0.2f), lower = cosf(way - foot - 0.75f), end = cosf(way - foot - 1.3f);

    pose->shoulder[side][0] = -going * mix(0.36f, mix(0.42f, 0.65f, stride->hurry), run) * upper - bent * mix(0.04f, -0.1f, run) + 0.8f * lean.ahead;
    pose->shoulder[side][1] = going * out * 0.12f * upper;
    pose->shoulder[side][2] = out * pace * mix(0.02f, 0.1f, run) + 0.5f * lean.aside;
    pose->forearm[side][0] = -bent * mix(0.18f, 1.15f, run) - going * mix(0.16f, 0.22f, run) * lower - 0.6f * fmaxf(0.0f, lean.ahead);
    pose->hand[side][0] = going * mix(0.1f, 0.05f, run) * -end;
    pose->hand[side][2] = going * out * 0.06f * end;
}

static void walk_body(const CoopStride *stride, float way, CoopSwayPose *pose) {
    float pace = stride->pace, run = stride->run, ahead = stride->ahead;
    float over = cosf(way - PI * stride->ground_part); /* 1 with the right foot under the hips, -1 with the left */
    float bounce = cosf(2.0f * (way - PI * stride->ground_part)), reach = cosf(way); /* reach: 1 with the right foot furthest ahead */
    float late = cosf(way - 0.25f), into = ahead > 0.0f ? ahead : -0.5f * ahead; /* (going back it leans ahead too, or it would fall) */

    /* the side in the air hangs lower, and the spine curves back over the foot that stands */
    pose->hips[1] = -0.17f * ahead * reach;
    pose->hips[2] = pace * mix(0.08f, 0.05f, run) * over;
    pose->waist[2] = -1.05f * pose->hips[2];
    pose->chest[2] = -0.75f * pose->hips[2];
    pose->hips_aside = -pace * mix(3.4f, 2.0f, run) * over;
    /* the shoulders turn against the hips, which the waist takes back */
    pose->waist[1] = -pose->hips[1];
    pose->chest[1] = ahead * mix(0.13f, 0.17f, run) * late;
    /* forwards into it, and a nod with each step */
    pose->hips[0] = 0.04f * run * pace * into;
    pose->waist[0] = pace * (mix(0.05f, mix(0.08f, 0.17f, stride->hurry), run) * into + 0.02f * bounce);
    pose->chest[0] = pace * (mix(0.03f, 0.07f, run) * into - 0.025f * cosf(2.0f * (way - PI * stride->ground_part) - 0.6f));
    /* walking it is highest over a foot, running lowest; upright at a walk, knees bent at a run */
    pose->hips_down = pace * (mix(-2.0f, 3.5f, run) + mix(-1.8f, 3.6f, run) * bounce);
}

/* Standing, the weight goes from one leg to the other and back, never quite the same way twice */
static void idle_body(float seconds, float idle, CoopSwayPose *pose) {
    float weight = idle * (0.65f * sinf(seconds * 0.55f) + 0.35f * sinf(seconds * 0.93f + 1.0f));
    float look = idle * (0.6f * sinf(seconds * 0.31f + 2.0f) + 0.4f * sinf(seconds * 0.74f));

    pose->hips_aside += 2.6f * weight;
    pose->hips[2] -= 0.045f * weight;
    pose->waist[2] += 0.06f * weight;
    pose->chest[1] += 0.05f * look;
    pose->neck[1] += 0.14f * look;
    pose->shoulder[COOP_FOOT_RIGHT][0] += 0.04f * look;
    pose->shoulder[COOP_FOOT_LEFT][0] -= 0.04f * weight;
}

void CoopSway_Pose(const CoopSway *sway, const CoopGait *gait, CoopSwayPose *pose) {
    const CoopStride stride = sway->stride;
    float way = 2.0f * PI * gait->phase;
    Lean lean = lean_of(sway, gait);

    memset(pose, 0, sizeof(*pose));
    pose->loose = gait->upright;
    walk_body(&stride, way, pose);
    swing_arm(lean, &stride, way, COOP_FOOT_RIGHT, pose);
    swing_arm(lean, &stride, way, COOP_FOOT_LEFT, pose);
    idle_body(sway->idle_seconds, 1.0f - stride.pace, pose);
    pose->hips[0] += 0.35f * lean.ahead;
    pose->waist[0] += 0.65f * lean.ahead;
    pose->hips[2] += 0.4f * lean.aside;
    pose->waist[2] += 0.6f * lean.aside;
    pose->chest[1] += sway->trail.at;
    /* the head undoes most of what is under it, and looks into a turn before the chest is there */
    pose->neck[0] -= 0.8f * (pose->hips[0] + pose->waist[0] + pose->chest[0]);
    pose->neck[1] -= 0.85f * (pose->hips[1] + pose->waist[1] + pose->chest[1]) + 0.6f * sway->trail.at;
    pose->neck[2] -= 0.7f * (pose->hips[2] + pose->waist[2] + pose->chest[2]);
}
