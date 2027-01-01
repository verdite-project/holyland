/* coop_swing.h: PC-only. A co-op player's figure's motion with the weapon in its hand (coop_motions.h), timed to its player's
   own and fitted to the stance it starts from and comes back to. A pose is how far everything is from the stance, so that all 0 is the
   stance, and two poses are blended by adding. Pure. */
#ifndef COOP_SWING_H
#define COOP_SWING_H

#include <stddef.h>
#include <stdint.h>

#include "coop_clear.h"
#include "coop_motions.h"

typedef enum {
    COOP_SWING_STRIKE, /* the whole of a swung weapon's motion */
    COOP_SWING_AIM,    /* a bow is drawn, and held so */
    COOP_SWING_LOOSE,
    COOP_SWING_PARTS
} CoopSwingPart;

/* What is not in the table: how far on a pose is, and what follows from the keys */
enum {
    COOP_WEIGHT = COOP_KEY_CHANNELS, /* 0 the stance, to 1 all the motion's */
    COOP_RIGHT_FOOT_LIFT,
    COOP_LEFT_FOOT_LIFT,
    COOP_ARROW_GONE, /* 1 from the shot until the next arrow is on */
    COOP_CHANNELS
};

typedef struct {
    float at[COOP_CHANNELS];
} CoopSwingPose;

/* When its player's own motion strikes: weapon_defs' draw_ready_frame and draw_last_frame */
typedef struct {
    float from, to;
} CoopSwingHit;

/* What the weapon's own file says (item_arm/iNNNN.arm), 30 frames a second */
typedef struct {
    float last_frame[2]; /* of its player's motion, and for a bow of its second, which lets go */
    float tip[3];        /* the far end of its blade, as it lies in the hand */
    uint8_t left_holds;  /* its player's left hand has something of its own: a bow, where a crossbow is in the right */
} CoopWeaponFile;

#define COOP_CURVE_KEYS 12 /* the stance's two counted */

typedef struct {
    uint32_t count;
    float length; /* frames until it is over; one that is held has none */
    float when[COOP_CURVE_KEYS];
    float at[COOP_CURVE_KEYS][COOP_CHANNELS], slope[COOP_CURVE_KEYS][COOP_CHANNELS];
} CoopCurve;

typedef struct {
    uint8_t ready; /* 0: there is none */
    CoopHands hands;
    CoopSwingHit hit;
    CoopWeaponFile file;
    CoopOutline right_holds, left_holds; /* the weapon, and a bow */
    CoopSwingPose stance; /* where the stance has everything, as the keys count */
    CoopCurve curves[COOP_SWING_PARTS];
} CoopSwing;

/* `motions`: how many it must have. 0: not such a file (every offset and number in it is checked) */
int CoopWeaponFile_Read(const uint8_t *file, size_t size, uint32_t motions, CoopWeaponFile *out);

/* Fits a weapon's motions to its player's times and to the stance, as its bones have it */
void CoopSwing_Make(CoopSwing *swing, const CoopMotions *motions, CoopHands hands, CoopSwingHit hit, const CoopWeaponFile *file,
                    float stance[COOP_POSE_BONES][16]);

/* How many frames a part goes on, until the figure is back in its stance; COOP_SWING_AIM goes on until another */
float CoopSwing_Length(const CoopSwing *swing, CoopSwingPart part);
void CoopSwing_Pose(const CoopSwing *swing, CoopSwingPart part, float frame, CoopSwingPose *pose);
/* A heavy weapon while its player goes somewhere, `part` of the way from 0 to 1: up before the chest, as its blow begins, and not in the way of
   the legs. Put on top of what the pose has, less the more of a motion there is; one hand's weapon stays as the walk has it */
void CoopSwing_Carry(const CoopSwing *swing, float part, CoopSwingPose *pose);
/* So much of one on top of so much of the other */
void CoopSwing_Blend(const CoopSwingPose *a, float a_part, const CoopSwingPose *b, float b_part, CoopSwingPose *out);

#endif
