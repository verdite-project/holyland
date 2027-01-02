/* coop_motions.h: PC-only. What a co-op player's figure does with each kind of weapon, the whole of it from the feet to the
   blade, as keys it goes through smoothly. A player sees only his own arms, and those were made for his eyes; these are made
   to be looked at from outside, as people fight: the weight goes back and then onto a foot that steps, the hips turn
   before the chest and the chest before the arm. Each is the same blow as its player's, from the same side, and lands when
   that one does.

   The joints of the keys were worked out by tools/coop_motions (where the hand and the blade go is given there). */
#ifndef COOP_MOTIONS_H
#define COOP_MOTIONS_H

#include <stdint.h>

#include "coop_joints.h"

/* Everything of the figure a motion moves. Lengths are the figure's own; the table's angles are degrees, a pose's radians */
typedef enum {
    COOP_HIPS_YAW, /* to its right, from straight ahead */
    COOP_HIPS_PITCH, /* forwards */
    COOP_HIPS_ROLL, /* to its left */
    COOP_CHEST_YAW, /* of the whole, not on top of the hips' */
    COOP_CHEST_PITCH,
    COOP_CHEST_ROLL,
    COOP_HIPS_LEFT, /* how far the hips go from over where it stands */
    COOP_HIPS_DOWN,
    COOP_HIPS_AHEAD,
    COOP_RIGHT_FOOT_AHEAD, /* from where the stance has it */
    COOP_RIGHT_FOOT_LEFT,
    COOP_RIGHT_FOOT_YAW,
    COOP_RIGHT_FOOT_HEEL, /* up, on its toes */
    COOP_LEFT_FOOT_AHEAD,
    COOP_LEFT_FOOT_LEFT,
    COOP_LEFT_FOOT_YAW,
    COOP_LEFT_FOOT_HEEL,
    COOP_RIGHT_JOINTS,
    COOP_LEFT_JOINTS = COOP_RIGHT_JOINTS + COOP_JOINTS,
    COOP_BLADE_TILT = COOP_LEFT_JOINTS + COOP_JOINTS, /* of the weapon in the fist, its point away from the thumb and on along the arm */
    COOP_RIGHT_SLIDE, /* of the weapon through the right hand, towards its point */
    COOP_LEFT_SLIDE, /* of a left hand that holds it too, towards its point */
    COOP_LOOKS, /* 0 to 1: how much it goes up and down with its player's look */
    COOP_DRAW, /* 0 to 1: how far a bow is held up to shoot, its string with the right hand */
    COOP_KEY_CHANNELS
} CoopChannel;

typedef struct {
    float when; /* 0 it begins, 1 it strikes, 2 it has struck, 3 it is back in the stance; between them, parts of the way */
    float at[COOP_KEY_CHANNELS];
} CoopKey;

typedef struct {
    float settles; /* frames from when it has struck, in which the weapon runs out and is brought back to the stance. Its player's motion may be over
                      long before: nothing so heavy stops with the blow */
    uint32_t count;
    const CoopKey *keys; /* the stance comes before the first and, but for an aim, after the last */
} CoopMotion;

typedef struct {
    const CoopMotion *strike; /* NULL: it shoots */
    const CoopMotion *aim, *loose;
} CoopMotions;

typedef enum { COOP_HANDS_ONE, COOP_HANDS_TWO, COOP_HANDS_BOW, COOP_HANDS_CROSSBOW } CoopHands;

/* By the number of the weapon's files on the disc (iNNNN); one it does not know has the plainest blow for its hands */
CoopMotions CoopMotions_Of(int number, CoopHands hands);

#endif
