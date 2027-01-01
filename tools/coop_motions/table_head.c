/* coop_motions.c: PC-only. (game/coop_motions.h) Written by tools/coop_motions/solve.py from its motions.py: change the motion
   there and not the numbers here. */
#include <stddef.h>

#include "coop_motions.h"

/* as CoopChannel has them: turns are yaw, pitch and roll; a foot ahead, to the left, turned, and its heel; an arm as CoopJoint */
#define TRUNK(...) __VA_ARGS__  /* hips, chest */
#define WEIGHT(...) __VA_ARGS__ /* the hips to the left, down, ahead */
#define FEET(...) __VA_ARGS__   /* right, left */
#define ARMS(...) __VA_ARGS__   /* right, left; then tilt, right slide, left slide, looks, draw */

