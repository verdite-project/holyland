/* coop_gait.h: PC-only. How a co-op player's figure walks: where its feet are, worked out from how far and which way
   the player went. A foot on the ground stays where it came down until its turn to step, whatever the body does, so
   walking, running, backing, side steps and turning on the spot are one thing. What bends to reach the feet is
   coop_leg.h's. Pure.

   Lengths are the figure's own (its leg is 83 long), y down. Directions are the world's in CoopGait_Step and the
   figure's, which faces -z, in CoopGaitPose; `facing` is the turn about y that takes the figure's into the world's. */
#ifndef COOP_GAIT_H
#define COOP_GAIT_H

#include <stdint.h>

enum { COOP_FOOT_RIGHT, COOP_FOOT_LEFT, COOP_FEET }; /* the right is on the figure's -x side */

/* Where a foot is in the stance the figure stands in */
typedef struct {
    float ankle[3]; /* from the ground under the figure */
    float yaw;
} CoopFootHome;

typedef struct {
    float place[3]; /* on the ground, from where the figure stands, along the world's axes */
    float yaw;      /* the world's */
    float from[3], from_yaw; /* where it was lifted */
    float swing;    /* 0 to 1, its way through a step */
    uint8_t lifted;
} CoopFoot;

/* All 0: a figure that has not stood anywhere yet */
typedef struct {
    CoopFoot feet[COOP_FEET];
    float velocity[3]; /* a second, smoothed */
    float facing;
    float phase;       /* 0 to 1, a step of each foot; the right comes down at 0 */
    float hips_turn;   /* towards where it goes */
    uint8_t placed;
    uint8_t striding;
} CoopGait;

typedef struct {
    float ankle[COOP_FEET][3];
    float foot_yaw[COOP_FEET];
    float foot_pitch[COOP_FEET]; /* the heel up, or the toes at less than 0 */
    float pace;        /* 0 standing, 1 walking or faster: how much of the stance gives way to the walk */
    float hips[3];     /* what the walk moves them by */
    float hips_turn;
    float chest_turn;
    float lean;        /* forwards */
    float arm_swing;   /* the left one forwards, the right one back */
    float arm_bend;
} CoopGaitPose;

/* One frame on, in which the figure went by travel. A way no one walks (a map change) puts the feet down afresh. */
void CoopGait_Step(CoopGait *gait, const CoopFootHome homes[COOP_FEET], const float travel[3], float facing, float seconds);
void CoopGait_Pose(const CoopGait *gait, const CoopFootHome homes[COOP_FEET], CoopGaitPose *pose);

#endif
