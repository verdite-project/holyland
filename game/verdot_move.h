/* verdot_move.h: PC-only. How mods' scripts change the way the player moves: a pace for their walking, and pushes, along the ground or
   up into a leap. The game's own collision goes on deciding where they end up. Nothing of it is in a save. The game's thread. */
#ifndef KF_VERDOT_MOVE_H
#define KF_VERDOT_MOVE_H

#include "common.h"
#include "port/verdot.h"

/* player_pace, player_set_pace, player_push, player_on_ground, player_moves_as_before */
extern const PortVerdotFunction verdot_move_functions[];

f32 VerdotMove_Pace(void); /* times the game's own walking speed: 1 without mods */

/* Player_Move, once this frame's fall is reckoned and before the player is moved by it: the pushes take their part of the way */
void VerdotMove_Push(void);

#endif
