/* coop_sway.h: PC-only. What the body above the legs does as a co-op player's figure walks (coop_gait.h): the hips tip
   and turn with the legs, the spine bends against them, the head stays level, and the arms hang looser and swing from
   the shoulder down, each joint a little behind the one above. Starting, stopping and turning throw the whole of it
   off balance, and it comes back as a weight on a spring does. Pure.

   Turns are radians about a bone's own axes, on top of the stance: x positive forwards (an arm: backwards), y to the
   figure's right, z to its left. */
#ifndef COOP_SWAY_H
#define COOP_SWAY_H

#include "coop_gait.h"

typedef struct {
    float at, speed;
} CoopSpring;

/* All 0: at rest */
typedef struct {
    CoopSpring lean, bank;  /* thrown forwards and to the left by a change of speed or a turn */
    CoopSpring trail;       /* how far the chest is behind the hips in a turn */
    float velocity[3];      /* the gait's, and its facing, a frame ago */
    float facing;
    float idle_seconds;
    uint8_t begun;
} CoopSway;

typedef struct {
    float hips[3], waist[3], chest[3], neck[3];
    float shoulder[COOP_FEET][3], forearm[COOP_FEET][3], hand[COOP_FEET][3]; /* by COOP_FOOT_ side */
    float hips_aside, hips_down; /* how far they move */
    float loose; /* 0 to 1: how much of the stance's hold on the arms is let go */
} CoopSwayPose;

/* One frame on, after the gait's */
void CoopSway_Step(CoopSway *sway, const CoopGait *gait, float seconds);
void CoopSway_Pose(const CoopSway *sway, const CoopGait *gait, CoopSwayPose *pose);

#endif
