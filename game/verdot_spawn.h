/* verdot_spawn.h: PC-only. Enemies and people that mods' scripts bring into play: one of the map's own list, where it belongs or where the
   script says. Its model is loaded first, as the game loads any enemy's near the player. Nothing of it is in a save. The game's thread. */
#ifndef KF_VERDOT_SPAWN_H
#define KF_VERDOT_SPAWN_H

#include "entity/entity.h"
#include "port/verdot.h"

/* spawn */
extern const PortVerdotFunction verdot_spawn_functions[];

/* Each game frame in play: those asked for come alive as soon as they are loaded */
void VerdotSpawn_Frame(void);

#endif
