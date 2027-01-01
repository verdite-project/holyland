/* aim_angles.h: PC-only. The way a place in the picture looks along, for magic aimed at a reticle (game/magic_aim.c),
   apart from the game's state, so that it is unit tested (tests/aim_angles_test.c). Angles are the game's: a positive
   pitch looks up, heights growing downwards. */
#ifndef GAME_AIM_ANGLES_H
#define GAME_AIM_ANGLES_H

typedef struct {
    float pitch, heading; /* radians */
} AimAngles;

/* How far the picture's edges are from its middle, as tangents: half its width and half its height a unit away */
typedef struct {
    float half_width, half_height;
} ViewSpan;

/* The angles of the place x, y (0 to 1 across and down the picture), seen by a camera that looks along `camera` */
AimAngles aim_angles(float x, float y, AimAngles camera, ViewSpan span);

#endif
