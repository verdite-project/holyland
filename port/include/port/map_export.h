/* The map editor's files from the disc played (kf4 --map-export): port/map_file/map_export.hpp
   with what the disc's tables say of the map. */
#ifndef PORT_MAP_EXPORT_H
#define PORT_MAP_EXPORT_H

#ifdef __cplusplus
extern "C" {
#endif

/* request: "MAP:FOLDER", for FOLDER/map.glb and FOLDER/map.json of the map with that number; "list:FOLDER", for
   FOLDER/maps.json, every map's number and name; or "creatureN:FOLDER", for FOLDER/creature_NNN.glb and .json, the kind
   of creature N of param/chr.prm (port/map_file/creature_gltf.hpp) and which motion each of its actions plays. The folder is made when it is missing. 1 when done, else 0 and the
   log says why. Main thread, after port_disc_open and port_disc_fixes_apply and before any mod: the maps are the
   disc's own. */
int port_map_export(const char *request);

#ifdef __cplusplus
}
#endif

#endif
