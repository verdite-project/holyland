/* coop_arm.h: PC-only. A co-op player's figure's arms and what they hold, put as a weapon's motion has them
   (coop_swing.h) on a body that already stands as it will (coop_pose.h). Pure. */
#ifndef COOP_ARM_H
#define COOP_ARM_H

#include "coop_bones.h"
#include "coop_swing.h"

/* From as the bones are, by the stance, to the pose by its weight times `part`. The right hand's weapon stays in its palm
   and off the body and the ground, and a left hand that holds it too stays on it all the way. `look`: radians up that its
   player looks, which the arms follow. */
void CoopArms_Place(const CoopSwing *swing, const CoopSwingPose *pose, float look, float part, float bones[COOP_POSE_BONES][16]);

#endif
