/* verdot_object.h: PC-only. A map's objects as mods' scripts see them: asked about, signalled, moved, turned, shown, animated and broken, as
   the game's own scripts do. An object's number is its map * PORT_MODS_OBJECT_ROWS + its row (port/mods.h). The game's thread. */
#ifndef KF_VERDOT_OBJECT_H
#define KF_VERDOT_OBJECT_H

#include "map/map.h"
#include "port/verdot.h"

/* object_... */
extern const PortVerdotFunction verdot_object_functions[];

/* -1: it is no object of a loaded map */
int64_t VerdotObject_Number(const MapObject *object);

#endif
