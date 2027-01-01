/* coop_pose.h: PC-only. How a co-op player's figure stands and moves: the 21 bones of the game's Equip screen
   (menu/equip/aNNN.mi2: a stance for each kind of weapon, breathing), its walk (coop_gait.h, coop_sway.h), and what a
   player does on top of it. Pure. */
#ifndef COOP_POSE_H
#define COOP_POSE_H

#include <stddef.h>
#include <stdint.h>

#include "coop_gait.h"
#include "coop_sway.h"

#define COOP_POSE_BONES 21
#define COOP_POSE_KEYS 8 /* of a bone at most; the disc's have 3 */

/* What it does besides going somewhere, which its place alone tells */
typedef enum {
    COOP_ACT_NONE,
    COOP_ACT_ATTACK, /* from here on played once each time the act's count changes, then none */
    COOP_ACT_CAST,
    COOP_ACT_HURT,
    COOP_ACT_DOWN, /* played once and held: lying there until another act */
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
} CoopSkeleton;

typedef struct {
    uint32_t stance_frame;
    uint32_t act_frame; /* since the act began */
    uint8_t act;
    float turn[COOP_POSE_BONES][3]; /* what is added to the stance now, radians; eased towards the act's */
    float lift, pitch;              /* of the whole figure: how far up, and lying on its back at -pi/2 */
    float busy;                     /* 0 to 1: its arms are at something other than walking */
    CoopGait gait;
    CoopSway sway;
} CoopMove;

/* Reads a stance. 0: not a skeleton of these bones (every offset and number in it is checked). */
int CoopSkeleton_Read(const uint8_t *file, size_t size, CoopSkeleton *skeleton);

void CoopMove_Begin(CoopMove *move, uint8_t act);
/* One game frame on, of which there are frames_a_second, in which the figure went by travel (in its own lengths, along
   the world's axes) and came to face facing (coop_gait.h) */
void CoopMove_Step(CoopMove *move, const CoopSkeleton *skeleton, const float travel[3], float facing, float frames_a_second);
/* The bones' matrices in the figure's own space: its feet at the origin, y down, facing -z; as sceVu0's matrices */
void CoopMove_Matrices(const CoopMove *move, const CoopSkeleton *skeleton, float bones[COOP_POSE_BONES][16]);

#endif
