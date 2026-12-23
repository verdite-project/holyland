/* verdot_world.h: PC-only. What mods' scripts may ask of the world: other maps, sounds and music, the story's flags, the maps' scripts, the
   shops. The game's thread. */
#ifndef KF_VERDOT_WORLD_H
#define KF_VERDOT_WORLD_H

#include "port/verdot.h"

extern const PortVerdotFunction verdot_world_functions[];

/* Each game frame, in play or not: a warp's heading, put when its map is there (the game's own changes of map keep the player's) */
void VerdotWorld_Frame(void);

#endif
