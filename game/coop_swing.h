/* coop_swing.h: PC-only. What a co-op player's figure does with the weapon in its hand. The game has a motion of the
   player's own arms for every weapon, as the player sees them (item_arm/iNNNN.arm); its arms are as long as the figure's and
   its weapons lie in the hand as the figure's do, so the figure's arms take that motion over, frame for frame: it strikes
   when its player does. The rest of the body, which no player sees of himself, is worked out from it here: the hips turn
   first, the chest after them and the arm last, and the weight goes onto a foot that steps. Pure.

   Turns and ways are the figure's: it faces -z, y down, its right on -x. Lengths are its own, angles radians. */
#ifndef COOP_SWING_H
#define COOP_SWING_H

#include <stddef.h>
#include <stdint.h>

#include "coop_turn.h"

#define COOP_SWING_FRAMES 64 /* of a motion at most, its first and last counted; the disc's have 46 */

enum { COOP_ARM_RIGHT, COOP_ARM_LEFT, COOP_ARMS };

typedef enum {
    COOP_SWING_STRIKE, /* the whole of a swung weapon's motion */
    COOP_SWING_AIM,    /* a bow is drawn, and held so */
    COOP_SWING_LOOSE,
    COOP_SWING_PARTS
} CoopSwingPart;

typedef enum {
    COOP_GRIP_ONE_HAND, /* the left arm is the stance's, with a shield or without */
    COOP_GRIP_TWO_HANDS,
    COOP_GRIP_BOW,      /* the bow in the left hand, the arrow in the right */
    COOP_GRIP_CROSSBOW  /* (read as a bow: its motions tell) */
} CoopGrip;

typedef struct {
    CoopTurn upper, forearm, hand;
    CoopTurn held; /* what is in this hand */
} CoopArmTurns;

/* How far the body below the arms is from standing */
typedef struct {
    float hips_yaw, chest_yaw;     /* of the whole, not one on top of the other; the right side back is more than 0 */
    float pitch;                   /* of the trunk, forwards */
    float roll;                    /* of the trunk, to its left */
    float hips_ahead, hips_down;
    float step, step_height;       /* of the foot that goes ahead */
    float heel;                    /* the other foot's, 0 to 1 */
    float looks;                   /* 0 to 1: how much it goes where its player looks, up or down; a wind-up does not */
    float off_arm;                 /* 0 to 1: the empty or shield arm thrown back against the blow */
} CoopSwingBody;

typedef struct {
    float weight;                  /* 0 the stance, to 1 all of this: of the arms, and already in `body` */
    CoopArmTurns arms[COOP_ARMS];
    float palms[COOP_ARMS][3];     /* where each palm is on what the right hand holds (a bow's left hand: unused) */
    CoopSwingBody body;
    float arrow;                   /* of a bow: 1 the arrow is there, 0 gone */
} CoopSwingPose;

/* One frame of a motion, as read */
typedef struct {
    CoopArmTurns arms[COOP_ARMS];
    float palms[COOP_ARMS][3];
    float chest_yaw;               /* the motion's own */
    float chest[3];                /* where the middle of its shoulders is */
    float right_wrist[3];          /* from its shoulder, in the arm's lengths */
    CoopSwingBody body;            /* what was worked out */
} CoopSwingFrame;

typedef struct {
    uint32_t frames; /* 0: there is none */
    CoopSwingFrame at[COOP_SWING_FRAMES];
} CoopSwingMotion;

/* When it strikes: weapon_defs' draw_ready_frame and draw_last_frame */
typedef struct {
    float from, to;
} CoopSwingHit;

typedef struct {
    CoopGrip grip;
    CoopSwingHit hit;
    float tip[3];  /* of what the right hand holds */
    float thrust;  /* 0 a cut, to 1 a stab */
    CoopSwingMotion motions[2]; /* a swung weapon has one; a bow is drawn by the first and let go by the second */
} CoopSwing;

/* Reads a weapon's motions. 0: it has none that can be used (every offset and number in the file is checked), and `swing`
   has no frames. */
int CoopSwing_Read(const uint8_t *file, size_t size, CoopGrip grip, CoopSwingHit hit, CoopSwing *swing);

/* How many frames a part goes on, until the figure is back in its stance; COOP_SWING_AIM goes on until another */
float CoopSwing_Length(const CoopSwing *swing, CoopSwingPart part);
void CoopSwing_Pose(const CoopSwing *swing, CoopSwingPart part, float frame, CoopSwingPose *pose);

/* An arm between two ways to hold it, joint by joint from the shoulder down, as arms move: no bone goes the long way round */
CoopArmTurns CoopArmTurns_Between(const CoopArmTurns *from, const CoopArmTurns *to, float part);
/* The same from an arm that hangs, which goes up over its head by the front and its own side (COOP_ARM_RIGHT or _LEFT), never by the back */
CoopArmTurns CoopArmTurns_Raise(int side, const CoopArmTurns *hanging, const CoopArmTurns *to, float part);
/* From the pose one act left the arms in over to the next act's: so much (0 to 1) of each, by its own weight, and the rest the
   stance */
void CoopSwing_Blend(const CoopSwingPose *from, float from_part, const CoopSwingPose *to, float to_part, CoopSwingPose *out);

#endif
