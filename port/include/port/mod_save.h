/* What mods add to a save: the mod section, kept in the same file after the game's own save image.

   The image is always a whole save the game without mods can load, and nothing a mod added is in it: where a map is
   a mod's own (port/map_file/custom_map.h), the image has what the disc's map of that number had, and a player who
   stands in such a map is, in the image, where they last stood in one of the disc's; a hand that holds a mod's sword
   is empty in the image. The section has the rest, by name ("my-mod/060", "my-mod/iron_key"), so it means the same
   whatever numbers the mods' things have the next time. What belongs to a mod that is not there now is kept and
   written again with the next save (but what was in hand or worn is then only carried).

   A save made with no mod's content in play, and none kept, has no section: its bytes are those of a save without
   mods.

   The section's bytes (little-endian, written byte by byte):
     0   "HLMODS\0\0"
     8   u32 format version (1)
     12  u32 the size of what follows unpacked
     16  u32 its size here
     20  zlib: a JSON object,
         { "mods": { "<mod>": { "name": "My Mod", "version": "1.0" } },   those it has things of
           "maps": { "<mod>/<map>": { "number": 60, "visited": true, "script_flags": "<hex>", ... } },
                                     (PortModMapState's fields, one all zeros left out; "number": what it had when the
                                     save was made, none if its mod was not there then)
           "place": { "map": "<mod>/<map>", "position": [x, y, z], "rotation": [x, y, z] },   in a mod's map
           "items": { "<mod>/<item>": { "count": 1, "shops": [0, 0, 3, 0, 0], "closed": true, "level": "<hex>" } },
                                     (PortModItemState; one that is as in a new game has no entry)
           "held": { "weapon": "<mod>/<item>", "helm": ..., "shortcut": ..., "spell": "<mod>/<magic>" },
           "magic": { "<mod>/<magic>": true },   what the player has learned of the mods'
           "lying": [ { "map": 5, "item": "<mod>/<item>", "record": "<hex>" },
                      { "map": "<mod>/<map>", "item": "135", "trigger": 200 } ],   (PortModLyingItem; a map or an item
                                     of the disc's is its number)
           "scripts": { "<mod>": { ... } },   each mod's scripts' `save` (port/verdot.h), those of mods not there kept
           "item_numbers": "<hex>" }  a hash of the mods' items and their numbers when the save was made
         A name it has that this build does not know is kept as it is.
   There is no checksum of its own: the file's covers it (port/save_files.h, port/quicksave.h).

   A save's way out: the game writes its image (Game_WriteSaveImage), in which game/mod_save.c gives this module the
   mods' part; the file's writer then takes the bytes (port_mod_section). In: the file's reader hands over what the
   file had (port_mod_section_offer), the game reads the image (Game_ReadSaveImage) and game/mod_save.c the mods' part.
   The game's thread only. */
#ifndef PORT_MOD_SAVE_H
#define PORT_MOD_SAVE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What the game keeps of a map (save/save_state.c): its row of each of these tables */
typedef struct {
    uint8_t visited;             /* map_visited_flags' bit */
    uint8_t script_flags[0x40];
    uint8_t object_flags[0x100]; /* map_entry_flags */
    uint8_t death_counts[0x40];  /* map_entry_counters */
    uint8_t pickup_counts[0x40];
    uint8_t dropped_items[0x140];
    uint8_t object_marks[0xA0];
} PortModMapState;

typedef struct {
    int map; /* its number now */
    float position[3], rotation[3];
} PortModPlace;

#define PORT_MOD_SAVE_SHOPS 5
#define PORT_MOD_SAVE_LEVEL 0x22
#define PORT_MOD_SAVE_RECORD 0x14

/* What the game keeps of an item */
typedef struct {
    uint8_t count;                            /* carried */
    uint8_t shop_stock[PORT_MOD_SAVE_SHOPS];
    uint8_t closed;                           /* 1: a script has put it away (LevelDef.state bit 0 clear) */
    uint8_t level[PORT_MOD_SAVE_LEVEL];       /* a weapon's or worn item's LevelRecord */
} PortModItemState;

typedef enum {
    PORT_MOD_HELD_WEAPON,
    PORT_MOD_HELD_SHIELD, /* then PlayerState.equipment's order */
    PORT_MOD_HELD_HELM,
    PORT_MOD_HELD_ARMOR,
    PORT_MOD_HELD_GAUNTLET,
    PORT_MOD_HELD_BOOT,
    PORT_MOD_HELD_RING,
    PORT_MOD_HELD_BRACELET,
    PORT_MOD_HELD_AMULET,
    PORT_MOD_HELD_SHORTCUT,
    PORT_MOD_HELD_SPELL, /* a magic (its row of param/magic.prm), not an item */
    PORT_MOD_HELD_COUNT
} PortModHeld;

/* An item dropped in a map, or placed on one of its triggers, where the item or the map is a mod's */
typedef struct {
    int map, item; /* their numbers now */
    int trigger;   /* TriggerItemRecord.trigger_id, -1: it lies where it was dropped */
    uint8_t record[PORT_MOD_SAVE_RECORD]; /* then its DroppedItemRecord, whose `item` means nothing here */
} PortModLyingItem;

/* ---- The game's side (game/mod_save.c) -------------------------------------------------------------------- */
/* A new game: nothing is kept from the one before */
void port_mod_save_new_game(void);
/* 1 when `map` is a mod's own, under whatever number */
int port_mod_save_is_mods_map(int map);

/* The section of the save being written: begun from what is kept, each of the mods' maps put in, and the player's
   place when it is in one; done, its bytes are port_mod_section's. */
void port_mod_save_begin(void);
void port_mod_save_put_map(int map, const PortModMapState *state);
void port_mod_save_put_place(const PortModPlace *place);
/* A mod's item; NULL: it is as in a new game */
void port_mod_save_put_item(int item, const PortModItemState *state);
/* A mod's magic, by its row; known: the player has learned it */
void port_mod_save_put_magic(int row, int known);
void port_mod_save_put_held(PortModHeld where, int item);
void port_mod_save_put_lying(const PortModLyingItem *lying);
void port_mod_save_done(void);

/* The save being read: what was offered is now what is kept. Then a map's state (0, and zeros, when the save has none)
   and the player's place (0 when it is the image's: not in a mod's map, or in one that is not there now). */
void port_mod_save_take(void);
int port_mod_save_get_map(int map, PortModMapState *state);
int port_mod_save_get_place(PortModPlace *place);
int port_mod_save_get_item(int item, PortModItemState *state); /* 0: as in a new game */
int port_mod_save_knows_magic(int row);
int port_mod_save_get_held(PortModHeld where);                 /* the item (or the magic), -1: the image's */
/* The one at `index` of those whose map and item are both there now; 0: no more */
int port_mod_save_get_lying(int index, PortModLyingItem *lying);

/* ---- The files' side -------------------------------------------------------------------------------------- */
/* The section of the last image the game wrote; NULL, *size 0: it needs none. Good until the next is written. */
const uint8_t *port_mod_section(size_t *size);

typedef enum {
    PORT_MOD_SECTION_OK,
    PORT_MOD_SECTION_MISSING, /* mods it has things of are not there now: port_mod_section_missing names them */
    PORT_MOD_SECTION_UNREAD,  /* not a section this build reads (a newer one's): kept, and written again as it is */
} PortModSectionState;

/* What a file had after its image (size 0: nothing), for the game to take when it reads that image. Copied. */
PortModSectionState port_mod_section_offer(const uint8_t *bytes, size_t size);
/* The mods of the section last offered that are not there now, "a-mod, another"; "" none */
const char *port_mod_section_missing(void);
/* Whether the section last offered was made with the same mods' maps and items under the same numbers as now: if not, the exact
   state beside a quick save has another game's numbers in it and is not to be used. */
int port_mod_section_same_numbers(void);

#ifdef __cplusplus
}
#endif

#endif
