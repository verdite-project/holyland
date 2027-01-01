/* coop_hand.h: PC-only. How a co-op figure's hands hold. The Equip screen's hands are one stiff shape, half open, with the handle beside
   it: nobody sees more there. Here the fingers close, and each weapon's handle goes through the middle of them, its edge to where the
   knuckles point. Pure. */
#ifndef COOP_HAND_H
#define COOP_HAND_H

#include "coop_bones.h"
#include "coop_motions.h"

#define COOP_BARE_HANDS 1000 /* the number of the files of no weapon */

typedef enum {
    COOP_HAND_OPEN,  /* as the Equip screen has it */
    COOP_HAND_HOLDS, /* closed on something */
    COOP_HAND_FIST   /* closed on nothing */
} CoopHandShape;

/* A weapon's handle, in the space of the bone that is held (its length is z) */
typedef struct {
    float middle[2]; /* x and y of the line through it */
    float radius; /* 0: there is none, or it is not known */
    float edge; /* (radians) from y, towards -x, to what it cuts with */
} CoopHandle;

/* By the number of the weapon's files on the disc (iNNNN); one it does not know lies as most do */
CoopHandle CoopHandle_Of(int number);

/* Puts what the right hand holds into it: the handle through the middle of the fist, turned so that the edge is the hand's own y */
void CoopHandle_Seat(const CoopHandle *handle, float bones[COOP_POSE_BONES][16]);

/* Each hand with this weapon in them, by COOP_ARM_RIGHT and _LEFT. `shielded`: there is a shield on the left */
typedef struct {
    CoopHandShape shape[2];
    float radius; /* of what they hold */
} CoopGrips;

CoopGrips CoopGrips_Of(int number, CoopHands hands, int shielded);

/* One point of a hand's model, in the hand's space, and the normal there, when the hand has this shape (`side`: COOP_ARM_RIGHT or _LEFT;
   `radius`: of what it holds) */
void CoopHand_Close(int side, CoopHandShape shape, float radius, float point[3], float normal[3]);

#endif
