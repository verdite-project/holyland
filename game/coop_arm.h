/* coop_arm.h: PC-only. A co-op figure's arms and what they hold, in a weapon's motion or out of one, on a trunk that is already where the
   motion has it (coop_trunk.h). A second hand stays on what the first holds, a bow's string stays with the hand that
   draws it, and nothing held goes into the ground or through the figure (coop_clear.h), whose legs are where they are to be. Pure. */
#ifndef COOP_ARM_H
#define COOP_ARM_H

#include "coop_bones.h"
#include "coop_hand.h"
#include "coop_swing.h"

#define COOP_LOOK_CHEST 0.35f /* how much of its player's look the chest follows; the arms do the rest */

typedef struct {
    float look;       /* radians up that its player looks */
    float part;       /* of the motion there is to be, 0 to 1 */
    float moving;     /* 0 standing in the stance, to 1 walking or thrown about: how far it is to be kept clear of itself beside the motion */
    float left_free;  /* 0 to 1: how far the left hand is off a two-handed weapon, at something else */
    CoopHandle handle; /* of what the right hand has: a second hand goes onto it */
    uint8_t shielded; /* the empty arm of the motion has a shield on it, and keeps it before the body */
} CoopArmsWay;

/* `stance`: the bones as the stance alone has them, where the hands are on the weapon as they are to be */
void CoopArms_Place(const CoopSwing *swing, const CoopSwingPose *pose, const CoopArmsWay *way, float stance[COOP_POSE_BONES][16],
                    float bones[COOP_POSE_BONES][16]);

#endif
