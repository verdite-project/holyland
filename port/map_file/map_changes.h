/* A mod's changes to a map (<mod>/maps/NNN.json): only what differs from the disc's map, so
   a mod holds none of the game's data.

     {
       "format": 1, "map": 99,
       "made_from": "<the SHA-256 of the disc's 099.map>",
       "changed": { "objects": { "12": { "position": [100, 0, -250] } }, "map": { "0": { "fog_color": [40, 40, 60] } } },
       "removed": { "items": [2] },
       "added":   { "enemies": [ { "copy_of": 3, "position": [0, 0, 0] } ] }
     }

   The lists and fields are map_file.cpp's tables. Numbers are the disc's map's: records keep theirs, since the game's
   saves know them by number. So one that is removed stays, put where and how the game never shows it, and those added
   go at the end. An added record starts as a copy of one of the map's, with no scripts and an id of its own; with
   "copy_of": [0, 12], of object 12 of the disc's map 0, whose models are then put in this map too
   (port/map_file/asset_import.hpp), as is the model of an item the map had none of. An object changed or added may
   have a "behaviour": a GDScript file in the mod's folder (port/verdot.h), which the map file does not hold: it is
   told to MapGame.object_behaviour.
   Where a field is an item ("item", and one of "params") it may be a mod's, by its name: "my-mod/iron_key"
   (port/content.h).

   Any thread; no state. */
#ifndef PORT_MAP_CHANGES_H
#define PORT_MAP_CHANGES_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MAP_CHANGES_MAX 64 /* files to one map */

/* Reads a file of the disc's archive ("099.map") whole: malloc'd, NULL when there is none */
typedef unsigned char *(*MapReadDisc)(const char *name, uint32_t *size);

/* The game that mods' maps are made for */
typedef struct {
    MapReadDisc read_disc;
    int (*item_number)(const char *name); /* a mod's item by "<mod>/<name>", -1: there is none */
    int (*add_message)(const char *text); /* the number the game will have a script's text (UTF-8) by, 0: no room */
    int (*creature_number)(const char *name); /* a mod's kind of creature by "<mod>/<name>", -1: none; may be NULL */
    /* a map object's script ("behaviour", a path in the mod's folder), for each that has one in a file that was
       applied; may be NULL */
    void (*object_behaviour)(const char *mod, int map, int object, const char *script);
} MapGame;

typedef struct {
    const char *mod;   /* whose it is, for the log */
    const char *json;  /* the file's text */
    size_t size;
    int applied;       /* (out) 0: left out, and the log says why */
    uint64_t replaces; /* (out) bit n: it changes a record that changes[n] changed too, and its own is used */
    int map;           /* the map's number: told with its objects' behaviours */
} MapChanges;

/* The map with every mod's changes, in order: a malloc'd file of *out_size bytes, or NULL when none was applied. A
   mod's file with something wrong in it is left out whole. At most MAP_CHANGES_MAX. */
unsigned char *map_changes_apply(const unsigned char *map, size_t size, MapChanges *changes, int count,
                                 const MapGame *game, size_t *out_size);

/* The model that a kind of item (the number in its file's name) lies on the ground with, from whichever map of the disc
   has it or from a mod's: as a map's file has it, malloc'd; NULL: there is none */
unsigned char *map_item_model(MapReadDisc read_disc, int kind, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif
