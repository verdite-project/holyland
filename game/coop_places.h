/* coop_places.h: PC-only. Co-op tells places in a map's own coordinates. On each machine the map the player is on lies at
   the origin and its neighbour at map_load_state.position, so the same spot has other numbers there. */
#ifndef COOP_PLACES_H
#define COOP_PLACES_H

#include "common.h"

/* Which of map_slots has the map (MapSlot.tag) loaded; -1: neither */
int CoopPlace_SlotOfMap(int tag);
int CoopPlace_MapOnDisc(int tag);
/* Between the coordinates of the map in `slot` and this machine's */
void CoopPlace_ToMap(int slot, const f32 world[3], f32 place[3]);
void CoopPlace_ToWorld(int slot, const f32 place[3], f32 world[3]);
f32 CoopPlace_Distance(const f32 a[3], const f32 b[3]);

#endif
