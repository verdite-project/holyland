/* What mods add to the game's items and change in them: <mod>/content.json, which Verdot (third_party/verdot) writes.

     {
       "format": 1,
       "items": {
         "blood_katana": { "like": 183, "name": "Blood Katana", "text": "It is thirsty.", "model": "models/katana.glb",
                           "attack": [40, 0, 10, 0, 0, 0, 0, 0, 0], "weight": 1.2, "reach": 320 },
         "iron_key":     { "like": 47, "name": "Iron Key", "text": "Cold to the touch." }
       },
       "changes": { "6": { "hp_heal": 80 } },
       "shops": { "0": { "iron_key": { "stock": 1, "price": 300, "pays": 20 }, "6": { "stock": "endless" } } },
       "creatures": { "bone_lord": { "like": 12, "hit_points": 400, "experience": 120, "size": 150, "drop": "iron_key",
                                     "drop_chance": 50, "behaviour": "scripts/bone_lord.gd" } },
       "creature_changes": { "56": { "hit_points": 300 } },
       "magic": { "blood_bolt": { "like": 1, "name": "Blood Bolt", "attack": [0, 0, 0, 0, 0, 0, 0, 0, 120], "mp_cost": 0,
                                  "behaviour": "scripts/blood_bolt.gd" } },
       "magic_changes": { "1": { "mp_cost": 3 } },
       "effects": { "blood_star": { "like": 14, "tint": "#c01020", "size": 200, "parts": { "1": { "speed": 20 } } } },
       "effect_changes": { "40": { "gravity": 4 } }
     }

   items    the mod's own, each by a name of small letters, digits and _: "<mod>/<name>" everywhere outside the mod. An
            item is first a copy of the game's item `like` (0 to 379; what kind of thing it is, the model and the sounds
            come from there), then has the fields given here. The fields are the table in port/content/param_fields.cpp.
            "model" is a glTF file in the mod's folder, made into the models the game has of an item: on the ground, in
            the menus, a weapon's in the hand and a weapon's or shield's on the doll (port/map_file/item_model.hpp says
            how it is to be). What it cannot give, such as armour on the doll, stays that of the item it is like.
            "behaviour" is a script in the mod's folder (port/verdot.h), for this item and for a change alike.
   changes  the game's own items by number: only the fields given change. Two mods may change one item; where they
            change one field, the later mod's is used.
   shops    by the number a script opens it with (open_trade), 0 to 4: what the shop has of an item when a game begins ("endless":
            never less), what it asks for one (0: not for sale) and what it pays for one (0: it will not have it). An
            item is a number, a name of this mod's, or "<mod>/<name>".

   creatures         kinds of creature of the mod's own, named as items are. A kind is first a copy of the game's kind
                     `like` (0 to 255, as a map's enemies have it: its body, its model, its motions and how it fights come
                     from there), then has the fields given here: the table in port/content/param_fields.cpp. A drop is an
                     item as in shops, or null for none. "behaviour" is a script in the mod's folder (port/verdot.h), for
                     each one of the kind in play. A map's enemy is one by "kind": "<mod>/<name>" (port/map_changes.h).
                     "model" is a glTF file in the mod's folder: a body of its own, with its own skeleton, motions and
                     pictures (port/map_file/creature_gltf.hpp says how it is to be; --map-export creatureN:DIR writes
                     one of the game's that way). Its sounds stay its like's. "actions": which of its animations, by
                     name, each of the game's actions plays ("3": "Walk"), 0 to 31 as the like's code asks for them;
                     an action not named plays the animation of the like's number for it, or the first when the body
                     has fewer. "thinks": true makes its behaviour its mind: the like's code no longer runs, and each
                     frame the behaviour's on_think gives it orders (game/verdot_creature.h); its attacks, guard,
                     senses, hurt and death are still the game's, from its fields. "melee" and "ranged": its three
                     attacks of each (action 20 + n and 23 + n), as a list of objects of the fields in
                     param_fields.cpp's creature_attacks; a melee attack's "hits" and a ranged one's "shots" a list of
                     three likewise; a null, or one left out, is the like's.
   creature_changes  the game's own kinds by number, as "changes" are for items; a "behaviour" too.

   magic          magic of the mod's own, named as items are: a copy of the game's row `like` of param/magic.prm (0 to
                  255; what it looks like and how it flies come from its "effect"), then its "name" and the fields in
                  port/content/param_fields.cpp. A mod's goes in one of the 31 rows the disc leaves unused, then after
                  the disc's: 799 for all mods. A weapon casts one by its "magic" (the use button, a blow, then the magic
                  button while it swings, with a full gauge) or "second_magic" (the same at its third level; a bow's
                  shot): its name, as an item's, or a number. A "behaviour" is told each cast and each hit
                  (port/verdot.h). A script or a story has the player learn one (game/mod_magic.h); "text" is what the
                  menus say of it, else what they say of `like`. The game's own spells are rows 1 to 90.
   magic_changes  the game's own rows by number, as "changes" are for items; a "behaviour" too.

   effects         effects of the mod's own, named as items are: what a magic's "effect" may name. Each is a copy of the game's
                   effect `like` (a record of param/sfx.prm, 0 to 1023: how it moves comes from there), then has the look of
                   `looks_like`, another of the game's (its model, pictures, sizes and colours), "tint" (shades of one
                   colour), "size" (a percentage) and the fields in port/content/param_fields.cpp. What it sets off (the
                   ball, its tail, its burst) are copies of its own too, with its tint and size; "parts" gives them
                   fields of their own, by the game's number. "on_end" and "then" name effects. 3072 for all mods,
                   these copies among them.
   effect_changes  the game's own by number, as "changes" are for items.

   The mods' items get the numbers after the game's, afresh at each start: mods in their order, a mod's items by name;
   the mods' kinds of creature likewise after the game's 256, and their magic the free rows, then those after the disc's. A number is never in a
   file; saves have the names (port/mod_save.h), and no save holds a kind or a mod's magic.

   port_mods_open reads and applies them (port/platform/mods.c), before the game starts; after that the answers do not
   change, and any thread may ask. */
#ifndef PORT_CONTENT_H
#define PORT_CONTENT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_CONTENT_DISC_ITEMS 380
#define PORT_CONTENT_ITEM_ROOM 4096 /* numbers there are (ITEM_ROOM, item/item.h) */
#define PORT_CONTENT_SHOPS 5
#define PORT_CONTENT_FIRST_MODEL 10000 /* LevelDef.file_number: from here on the files are made from mods' models */
#define PORT_CONTENT_ENDLESS 255
#define PORT_CONTENT_DISC_CREATURES 256 /* param/chr.prm's records: kinds of creature */
#define PORT_CONTENT_SCRIPT_MIND 0x5F   /* EntityParams.entity_type of a kind whose script thinks (game/verdot_creature.h) */

/* One past the last item: 380 with no mods' items */
int port_content_item_limit(void);
/* The game's item that `item` was first a copy of; itself for one of the game's own, -1: there is no such item */
int port_content_item_like(int item);
/* The message that describes a mod's item, 0: it has none (or is not a mod's) */
int port_content_item_text(int item);
/* "<mod>/<name>" of a mod's item, NULL: not one */
const char *port_content_item_name(int item);
/* "<mod>/<path in its folder>" of the script that is its behaviour (port/verdot.h), NULL: none */
const char *port_content_item_behaviour(int item);
/* The number of "<mod>/<name>", or of "23" for one of the game's own; -1: there is none now */
int port_content_item_number(const char *name);

/* One past the last kind of creature: 256 with no mods' kinds */
int port_content_creature_limit(void);
/* "<mod>/<name>" of a mod's kind of creature, NULL: not one */
const char *port_content_creature_name(int kind);
/* "<mod>/<path in its folder>" of the script that is the behaviour of each creature of a kind, NULL: none */
const char *port_content_creature_behaviour(int kind);
/* The kind of "<mod>/<name>"; -1: there is none now */
int port_content_creature_number(const char *name);

#define PORT_CONTENT_DISC_MAGIC 256 /* param/magic.prm's rows */
#define PORT_CONTENT_MAGIC_ROOM 1024 /* rows there are (FX_TABLE_ROOM, effect/effect.h) */
/* One past the last row of magic: 256 when the mods' fit in those the disc leaves unused */
int port_content_magic_limit(void);
/* The row of "<mod>/<name>", or of "12" for one of the game's own; -1: there is none now */
int port_content_magic_row(const char *name);
/* "<mod>/<name>" of a mod's magic, NULL: not one */
const char *port_content_magic_name(int row);
/* The game's row that a mod's is like; -1: it is not a mod's */
int port_content_magic_like(int row);
/* The message that describes a mod's (content.json's "text"); 0: it gave none */
int port_content_magic_text(int row);
/* "<mod>/<path in its folder>" of the script that is its behaviour, NULL: none */
const char *port_content_magic_behaviour(int row);

#define PORT_CONTENT_DISC_EFFECTS 1024 /* param/sfx.prm's records */
#define PORT_CONTENT_EFFECT_ROOM 4096 /* (effect_table, effect/effect.c) */
/* One past the last effect: 1024 with no mods' effects */
int port_content_effect_limit(void);
/* The number of "<mod>/<name>", or of "40" for one of the game's own; -1: there is none now */
int port_content_effect_number(const char *name);

/* The model the items of a kind (LevelDef.file_number) lie on the ground with, a mod's or the disc's, as a map's file has
   it: malloc'd, NULL: there is none. Reads the disc: not for every frame. */
unsigned char *port_content_lying_model(int kind, size_t *size);

typedef struct {
    int shop;  /* 0 to 4, as open_trade has it */
    int item;
    int stock; /* when a game begins, to 99, or PORT_CONTENT_ENDLESS; -1: as it is */
    int price; /* what it asks, -1: as it is */
    int pays;  /* what it pays, -1: as it is */
} PortShopLine;

/* The shops' lines, in the order they are to be applied; how many */
int port_content_shop_lines(const PortShopLine **lines);

#ifdef __cplusplus
}
#endif

#endif
