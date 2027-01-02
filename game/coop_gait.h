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
    float pitch;    /* CoopGaitPose's */
    uint8_t lifted;
} CoopFoot;

/* All 0: a figure that has not stood anywhere yet */
typedef struct {
    CoopFoot feet[COOP_FEET];
    float velocity[3]; /* a second, smoothed */
    float facing;
    float phase;       /* 0 to 1, a step of each foot; the right comes down at 0 */
    float hips_turn;   /* towards where it goes */
    float hips_turn_speed; /* a second */
    uint8_t backing;   /* it goes back, so that is away from it */
    uint8_t placed;
    uint8_t striding;
    float upright;     /* 0 in its stance to 1 in a walker's posture, which it takes a moment to go between */
    float lasting_speed; /* its speed, which a turn back through standing still does not bring down at once */
    float usual_speed; /* of the last moments: whether it walks or runs goes by this, not by each frame's */
} CoopGait;

typedef struct {
    float ankle[COOP_FEET][3];
    float foot_yaw[COOP_FEET];
    float foot_pitch[COOP_FEET]; /* the heel up, or the toes at less than 0 */
    float pace;        /* 0 standing, 1 walking or faster: how much of the stance gives way to the walk */
    float hips_turn;   /* towards where it goes */
    float upright;     /* CoopGait's */
} CoopGaitPose;

/* What its speed is walked like */
typedef struct {
    float speed;
    float pace, run;     /* 0 standing to 1 walking, and 0 walking to 1 running */
    float hurry;         /* 0 at a jog to 1 as fast as it can */
    float ahead, aside;  /* the way it goes, of a unit's length: ahead and to the +x side of its hips */
    float cycle_seconds; /* a step of each foot */
    float ground_part;   /* how much of that a foot is on the ground */
} CoopStride;

/* One frame on, in which the figure went by travel. A way no one walks (a map change) puts the feet down afresh. */
void CoopGait_Step(CoopGait *gait, const CoopFootHome homes[COOP_FEET], const float travel[3], float facing, float seconds);
CoopStride CoopGait_Stride(const CoopGait *gait);
/* The ankle of a foot rolled about its ball, heel up, or about its heel, toes up (pitch below 0) */
void CoopGait_RollFoot(float height, float pitch, float yaw, float ankle[3]);
void CoopGait_Pose(const CoopGait *gait, const CoopFootHome homes[COOP_FEET], CoopGaitPose *pose);

#endif
