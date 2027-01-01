/* coop_bones.h: PC-only. The 21 bones of the Equip screen's figure (menu/equip/aNNN.mi2) by what they are: the legs hang
   from the hips, the rest from the spine. It faces -z, y down; its right, on -x, is the side that holds the weapon. */
#ifndef COOP_BONES_H
#define COOP_BONES_H

#define COOP_POSE_BONES 21

enum { HIPS, RIGHT_THIGH, RIGHT_SHIN, RIGHT_FOOT, LEFT_THIGH, LEFT_SHIN, LEFT_FOOT, WAIST, CHEST, NECK, HEAD,
       RIGHT_SHOULDER, RIGHT_ARM, RIGHT_FOREARM, RIGHT_HAND, RIGHT_HELD, LEFT_SHOULDER, LEFT_ARM, LEFT_FOREARM, LEFT_HAND, LEFT_HELD };

#endif
