/* A map of a mod's own: <mod>/maps/NNN/map.json, with its geometry in map.glb beside it. NNN is 000 to 127: one of the
   disc's maps is replaced by it, any other number is a new map. Holyland makes the game's map file of it at start, from
   these and the player's own disc, so the mod holds none of the game's data.

     {
       "format": 1, "title": "The Flooded Keep",
       "sounds_of": 99,
       "settings": { "start_position": [0, 0, 0], "start_heading": 1.57, "fog_color": [20, 20, 15], "music": 5 },
       "fogs":   [ { "color": [20, 20, 15], "near": 800, "far": 6000 } ],
       "lights": [ { "ambient": [0.3, 0.3, 0.3], "color_1": [0.4, 0.4, 0.3], "directions_y": [-1, 0, 0] } ],
       "rooms":  { "Hall": { "fog": 0, "light": 0, "kind": "room", "link": 0 } },
       "materials": { "Water": { "draw": "mixed", "collision": "water" }, "Grass": { "sound": 2 } },
       "links":  [ { "map": 99, "position": [0, 0, 5000], "their_room": 12 } ],
       "objects": [ { "copy_of": [99, 12], "position": [0, 0, 300], "id": 1 } ],
       "enemies": [ { "copy_of": [0, 3], "position": [100, 0, 300] } ],
       "items":   [ { "item": 23, "position": [0, 0, 100] } ],
       "script": "script 32767\n show_notice ...\n end\n"
     }

   Only "format" is needed, and one room in map.glb. Positions here are the game's: centimetres, y down.

   map.glb: every node with a mesh is a room, placed where it is, in metres with y up as glTF has it. A node named as a
   room with "_collision" after it is what the player walks on and into there; without one it is the room's own
   triangles. "rooms" says more about those it names:
     kind     "room"; "sky": drawn round the player wherever they are; "late": drawn after everything (glass, water)
     fog, light   which of "fogs" and "lights" it is drawn with
     link     which of "links" begins in it: that map is loaded once the player is in this room
     waits    the game waits here until the linked map is there, or the player could walk off this one's end. true for a
              room with a link unless it is set; with a room before it that has the link and "waits": false, the wait is
              seldom seen
     id       1 to 255: what the script knows it by (move_prop_to...)
   "materials", by the materials' names:
     draw       "solid", "cutout" (what is clear is left out), "mixed" (see-through), "added" (light). Without it,
                glTF's own alpha mode.
     collision  "auto" (sorted into floors, steps, walls and ceilings), "none", "floor", "wall", "ceiling" (stops magic
                and sight, not the player), "water", "hazard" ("sound" is then what it does, 0: kills), "barrier"
                (stops enemies only). Water and hazards hold nobody up: the floor is another material. Without it
                "auto", or "none" for what is drawn "added".
     sound      what a floor or wall sounds like, 0 to 7
   sounds_of: the disc's map whose sounds (steps, doors, its objects') it has, 99 without it; its music too unless
   "settings" names one ("music": NNN of the disc's snd/bgmNNN).
   fogs, lights: at most 32; fields of lights are map_file.cpp's. Fog is all there is to see at "far".
   links: map `map` begins where `position` is in this one. "their_room" is for a map of the disc: the room of it the
   way leads to, from which it then leads back here (custom_map_link_back).
   objects, enemies: "copy_of" is [map of the disc, its number there], then fields as in map_changes.h, and "id": what
   the script knows it by.
   items: "item", and fields. An item is the game's by number or a mod's by name, "my-mod/iron_key" (port/content.h),
   as in "params" and the script.
   script: port/map_file/script_text.hpp, with messages in quotes and the map's own flags ("here").

   Any thread; no state. */
#ifndef PORT_CUSTOM_MAP_H
#define PORT_CUSTOM_MAP_H

#include <stddef.h>
#include <stdint.h>

#include "map_changes.h" /* MapGame */

#ifdef __cplusplus
extern "C" {
#endif

#define CUSTOM_MAP_LINKS 32
#define CUSTOM_MAP_NUMBERS 128 /* the game keeps a row for as many (port/mod_save.h saves the mods') */
#define CUSTOM_MAP_MOST_BYTES 0x480000 /* of its file (MapFile::kFileRoom) */

typedef struct {
    int map;
    const char *json; size_t json_size;
    const unsigned char *glb; size_t glb_size;
    const char *mod; /* whose it is: told with its objects' behaviours (MapGame.object_behaviour) */
} CustomMap;

/* The map's file, malloc'd, of *out_size bytes; NULL when something is wrong with it, with what said in problem. What
   was made smaller or left out to fit is in the log. */
unsigned char *custom_map_build(const CustomMap *map, const MapGame *game, size_t *out_size, char *problem,
                                size_t problem_size);

/* The disc's maps it leads to that should lead back (those with "their_room"), into maps; how many. */
int custom_map_links_back(const CustomMap *map, int maps[CUSTOM_MAP_LINKS]);

/* Map `to`'s file with the way back to the custom map made: malloc'd, of *out_size bytes; NULL with problem said. */
unsigned char *custom_map_link_back(const CustomMap *map, int to, const unsigned char *file, size_t size,
                                    size_t *out_size, char *problem, size_t problem_size);

/* The title in its map.json, or 0: none */
int custom_map_title(const char *json, size_t json_size, char *title, size_t title_size);

#ifdef __cplusplus
}
#endif

#endif
