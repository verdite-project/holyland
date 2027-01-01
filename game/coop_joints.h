/* coop_joints.h: PC-only. A co-op figure's arm as its joints: how each is bent, as a person's are. Motions are made, kept
   within what a joint can do, and blended in these, so that no wrist or elbow goes where none goes. A left arm's are
   a right arm's in a mirror. Pure.

   Angles are radians. */
#ifndef COOP_JOINTS_H
#define COOP_JOINTS_H

#include "coop_bones.h"
#include "coop_turn.h"

enum { COOP_ARM_RIGHT, COOP_ARM_LEFT, COOP_ARMS };

typedef enum {
    COOP_JOINT_RAISE,    /* the upper arm from its easiest way (ahead, a little out and down): up */
    COOP_JOINT_ACROSS,   /* and across the chest; out to its own side below 0 */
    COOP_JOINT_TURN,     /* the upper arm about its own length */
    COOP_JOINT_BEND,     /* the elbow; 0 is straight */
    COOP_JOINT_ROLL,     /* the forearm about its own length: 0 thumb up, palm up above it, palm down below */
    COOP_JOINT_WRIST_UP, /* towards the thumb */
    COOP_JOINT_WRIST_IN, /* towards the palm */
    COOP_JOINTS
} CoopJoint;

typedef struct {
    int shoulder, arm, forearm, hand, held; /* bones */
    float palm[3];                          /* where a hand holds, in the hand */
} CoopArmBones;

extern const CoopArmBones coop_arm_bones[COOP_ARMS];

void CoopJoints_Of(int side, float bones[COOP_POSE_BONES][16], float joints[COOP_JOINTS]);
/* Bends the arm by this much more, from the shoulder down to what is in the hand, which stays as it lay there. A turn or a
   roll is spread over the bones that share it, and the shoulder goes a little after the arm, so that it keeps its shape. */
void CoopJoints_Add(int side, const float more[COOP_JOINTS], float bones[COOP_POSE_BONES][16]);

/* The whole arm about its shoulder, and what it holds */
void CoopArm_Turn(int side, CoopTurn turn, float bones[COOP_POSE_BONES][16]);
/* As near to `wrist` as the arm is long, its elbow on the side it was; the hand keeps its turn in the world */
void CoopArm_Reach(int side, const float wrist[3], float bones[COOP_POSE_BONES][16]);
/* How far a hand may be from its shoulder */
float CoopArm_Length(int side, float bones[COOP_POSE_BONES][16]);

void CoopBone_Point(const float bone[16], const float point[3], float out[3]);    /* of the bone's own space, in the figure's */
void CoopBone_Inside(const float bone[16], const float at[3], float out[3]);      /* and the other way about */
/* These bones, as one stiff thing, turned about a point of the figure's */
void CoopBones_TurnAbout(const int *which, int count, const float about[3], CoopTurn turn, float bones[COOP_POSE_BONES][16]);

#endif
