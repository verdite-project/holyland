/* Map objects added by mods (port/map_file/map_changes.h) and the game's saves. The game keeps four bits for each object of
   a map it has been in (map_entry_flags), by the object's number. For an object added since, they were never written:
   read as they are, it would be switched off for good. So the port keeps, in the last of the map's entries (no map has
   that many objects), how many added objects the map had when its bits were last written.

   game/map_additions.c. The game's thread. Patched into map_object/map_object.c. */
#ifndef PORT_MAP_ADDITIONS_H
#define PORT_MAP_ADDITIONS_H

/* Whether object `index` of the map in slot `map` was added since the map's bits were last written: it starts as on a
   first visit */
int MapAdditions_IsNew(int map, int index);

/* (the map's bits are written: the player leaves it, or saves) keeps how many added objects it has */
void MapAdditions_Remember(int map);

#endif
