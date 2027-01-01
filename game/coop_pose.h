/* coop_pose.h: PC-only. How a co-op player's figure stands and moves: the 21 bones of the game's Equip screen
   (menu/equip/aNNN.mi2: a stance for each kind of weapon, breathing), its walk (coop_gait.h, coop_sway.h), and what a
   player does on top of it. Pure. */
#ifndef COOP_POSE_H
#define COOP_POSE_H

#include <stddef.h>
#include <stdint.h>

#include "coop_bones.h"
#include "coop_gait.h"
#include "coop_hand.h"
#include "coop_sway.h"
#include "coop_swing.h"

#define COOP_POSE_KEYS 8 /* of a bone at most; the disc's have 3 */

/* What it does besides going somewhere, which its place alone tells */
typedef enum {
    COOP_ACT_NONE,
    COOP_ACT_ATTACK, /* from here on played once each time the act's count changes, then none */
    COOP_ACT_CAST,
    COOP_ACT_HURT,
    COOP_ACT_DOWN, /* played once and held: lying there until another act */
    COOP_ACT_AIM,  /* a bow drawn and held, until another */
    COOP_ACT_LOOSE,
    COOP_ACT_RECOIL, /* the swing it was in struck what does not give */
    COOP_ACT_COUNT
} CoopAct;

typedef struct {
    float frame, length; /* in the game's frames */
    float move[3], move_in[3], move_out[3];
    float turn[3], turn_in[3], turn_out[3];
} CoopPoseKey;

typedef struct {
    uint32_t frames; /* the stance's length */
    struct {
        int parent; /* -1: the hips */
        uint32_t key_count;
        CoopPoseKey keys[COOP_POSE_KEYS];
    } bones[COOP_POSE_BONES]; /* a parent comes before its children */
    uint8_t order[COOP_POSE_BONES];
    uint8_t armed; /* not the file's: whoever reads it says whether a weapon is in the right hand, which then swings less */
    uint8_t shielded; /* (and whether a shield is on the left) */
    CoopHandle handle; /* (and the handle of that weapon, which goes through the fist) */
    CoopSwing swing; /* nor is this: what it does with that weapon (CoopSkeleton_Wield); until it is ready, one blow made up for all */
} CoopSkeleton;

#define COOP_FRAME_NOT_TOLD (-1.0f)

typedef struct {
    uint32_t stance_frame;
    uint32_t act_frame; /* since the act began */
    uint8_t act;
    float turn[COOP_POSE_BONES][3]; /* what is added to the stance now, radians; eased towards the act's */
    float lift, pitch;              /* of the whole figure: how far up, and lying on its back at -pi/2 */
    float carried;                  /* 0 to 1: how far a heavy weapon is up before the chest, out of the way of walking legs */
    float busy;                     /* 0 to 1: its arms are at something other than walking */
    CoopSwingPose swing, swing_from; /* with its weapon now, and when the act began, from which it goes over */
    float swing_frame, struck_frame; /* of the weapon's motion: now, and when it struck something hard */
    float told_frame;                /* where its player's own motion is; COOP_FRAME_NOT_TOLD: it goes at its own pace */
    float look, told_look;           /* how far up its player looks, radians: now, and as last told */
    CoopGait gait;
    CoopSway sway;
} CoopMove;

/* Reads a stance. 0: not a skeleton of these bones (every offset and number in it is checked). */
int CoopSkeleton_Read(const uint8_t *file, size_t size, CoopSkeleton *skeleton);
/* Gives it a weapon to use: its file (item_arm/iNNNN.arm, whose number this is), the hands weapon_defs says it takes (either of a
   bow's two kinds: which, the file tells) and when it strikes. 0: the file has no motion, and there is none for the figure */
int CoopSkeleton_Wield(CoopSkeleton *skeleton, const uint8_t *file, size_t size, int number, CoopHands hands, CoopSwingHit hit);

/* The weapon as its model has it, when that is known: what is in the right hand, and a bow in the left (coop_clear.h). After CoopSkeleton_Wield */
void CoopSkeleton_Outline(CoopSkeleton *skeleton, const CoopOutline *right_holds, const CoopOutline *left_holds);

void CoopMove_Begin(CoopMove *move, uint8_t act);
/* Before a step: how far its player's own motion is, which the figure's keeps to without a jump (it stands still while the
   player's does, when a sword casts its magic) */
void CoopMove_Told(CoopMove *move, float frame);
/* How far up its player looks (radians, down below 0): where its weapon goes, as in its own player's view */
void CoopMove_Look(CoopMove *move, float up);
/* One game frame on, of which there are frames_a_second, in which the figure went by travel (in its own lengths, along
   the world's axes) and came to face facing (coop_gait.h) */
void CoopMove_Step(CoopMove *move, const CoopSkeleton *skeleton, const float travel[3], float facing, float frames_a_second);
/* The bones' matrices in the figure's own space: its feet at the origin, y down, facing -z; as sceVu0's matrices */
void CoopMove_Matrices(const CoopMove *move, const CoopSkeleton *skeleton, float bones[COOP_POSE_BONES][16]);

#endif
