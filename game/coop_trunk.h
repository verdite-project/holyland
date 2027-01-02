/* coop_trunk.h: PC-only. The body above a co-op figure's legs, turned and bent by a weapon's motion on top of how it stands
   or walks: the hips, the chest on them, and the head, which stays on what it looks at. Pure. */
#ifndef COOP_TRUNK_H
#define COOP_TRUNK_H

#include "coop_bones.h"
#include "coop_swing.h"

/* The hips' and the chest's yaw, pitch and roll, as a key has them (CoopChannel) */
void CoopTrunk_Of(float bones[COOP_POSE_BONES][16], float hips[3], float chest[3]);

typedef struct {
    float look;    /* radians up that its player looks */
    float part;    /* of the whole motion, 0 to 1 */
    float walking; /* 0 to 1: the hips and the weight are the walk's own, more and more */
    float upright; /* 0 to 1: how much of the stance's own twist the walk has let go */
} CoopTrunkWay;

void CoopTrunk_Turn(const CoopSwingPose *pose, const CoopSwingPose *stance, const CoopTrunkWay *way, float bones[COOP_POSE_BONES][16]);

#endif
