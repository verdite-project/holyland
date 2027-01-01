/* coop_clear.h: PC-only. Keeps a co-op figure's weapon and arms out of its own body. Its motions are made clear of it
   standing (tools/coop_motions); walking, looking up or down, and going from one motion to another bring the two together.
   What is moved goes the least way that is enough, and to the front rather than the back, so that a blade on its way across a leg
   goes over it. Pure. */
#ifndef COOP_CLEAR_H
#define COOP_CLEAR_H

#include <stdint.h>

#include "coop_bones.h"

#define COOP_OUTLINE_SLICES 10

/* The edges of something held, along its length (the hand's z, a blade's point at -z) */
typedef struct {
    float from, to; /* (from the point; 0 and 0: nothing is held) */
    float low[COOP_OUTLINE_SLICES], high[COOP_OUTLINE_SLICES], middle[COOP_OUTLINE_SLICES]; /* its edges' y and its middle's x, from `from` to `to` */
} CoopOutline;

/* From its model's points, of 16 bytes each, 3 floats first (CoopFigure_WeaponPoints). 0: there are none, or one is out of all bounds */
int CoopOutline_Of(const uint8_t *points, uint32_t count, CoopOutline *outline);
/* Of a thing that is not known but for its far end: a line to it from the hand */
void CoopOutline_Line(const float tip[3], CoopOutline *outline);

/* What a hand and what it holds are kept clear of */
typedef enum {
    COOP_CLEAR_OF_BODY,
    COOP_CLEAR_OF_BODY_AND_ARM /* and of the other arm */
} CoopClearOf;

/* `part`, 0 to 1: how much of the way out is gone. The hand keeps its turn, so the blade goes where it was to, beside that */
void CoopClear_Hand(int side, const CoopOutline *held, CoopClearOf of, float part, float bones[COOP_POSE_BONES][16]);
/* The elbow swung out about the line from shoulder to hand until the forearm is clear; the hand stays */
void CoopClear_Elbow(int side, float part, float bones[COOP_POSE_BONES][16]);

#endif
