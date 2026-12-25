/* Mods' scripts: GDScript, run by Godot's own engine built as a library (libverdot; third_party/verdot/tools/
   build_runtime.py builds it from the version in its runtime/godot.lock, trimmed to GDScript and Godot's core, with
   its runtime/patches).

   A mod has scripts when its folder has .gd files. Such a mod is off until the player turns it on, as one with a
   plugin is (port/mods.h), and the library is loaded the first time a mod on has them: with none, nothing of Godot is
   in the program.

   The scripts' project. At start the game makes a Godot project in <data folder>/verdot/run, its res://:
     res://addons/verdot/holyland/api/   the classes a script is written against, the same files as the editor's
                                   (third_party/verdot/godot; beside the program in verdot/)
     res://mods/<mod>/...          each mod's .gd and .tres files, as they are in its folder
   so a script names another file the way it does in Verdot ("res://mods/my-mod/items/blood_gem.tres"). A script that
   says `class_name` is refused, with its mod's other scripts: those names are one list for every mod (preload instead).

   What runs a mod's scripts:
     mod.json "script": "main.gd"          one for the whole mod (HolylandModBehavior), started with the game
     content.json "behaviour": "x.gd"      an item's (HolylandItemBehavior, HolylandWeaponBehavior, HolylandWornBehavior),
                                           a creature kind's (HolylandCreatureBehavior) or a magic's
                                           (HolylandMagicBehavior): a file in the mod's folder
     a map's object "behaviour": "x.gd"    a map object's (HolylandObjectBehavior), in maps/NNN.json or
                                           maps/NNN/map.json (port/map_file/map_changes.h)
   (port/content.h has content.json.)

   Threads: everything here is the game's thread, and so is every script: Godot runs on a fiber of its own (8 MB, in
   the host's float mode, never in a save state: port/platform.h), switched to from the game's frame. A call that runs
   longer than PORT_VERDOT_STUCK_MS is stopped by a watchdog thread at its next loop (runtime/patches: the library's
   changes); a script's error is said in the log with its file and line, and a behaviour with
   PORT_VERDOT_ERRORS_OFF errors is turned off until the next start, with a notice. */
#ifndef PORT_VERDOT_H
#define PORT_VERDOT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_VERDOT_SLOW_MS 2      /* a frame's scripts that take longer are said in the log (once a minute at most) */
#define PORT_VERDOT_STUCK_MS 2000  /* a call that runs longer is stopped */
#define PORT_VERDOT_ERRORS_OFF 5   /* a behaviour with this many errors is turned off */

/* ---- The game's side: what happens, told to the scripts ------------------------------------------------------- */

typedef enum {
    PORT_VERDOT_FRAME,        /* each game frame in play: (frames: game frames since the last, at 60 a second) */
    PORT_VERDOT_LOADED,       /* a save was loaded or a new game begun: () */
    PORT_VERDOT_MAP_ENTERED,  /* (map) */
    PORT_VERDOT_ITEM_USED,    /* the player used a carried item: (item) */
    PORT_VERDOT_WEAPON_HIT,   /* the player's weapon hurt an enemy: (item, enemy, damage, killed) */
    PORT_VERDOT_PLAYER_HIT,   /* the player was hurt: (damage, the enemy who did it, -1: none known); each worn item's
                                 behaviour and the mods' */
    PORT_VERDOT_CREATURE_APPEARED, /* an enemy or one of the game's people came into play: (kind, enemy) */
    PORT_VERDOT_CREATURE_GONE,     /* and left it, dead and cleared or its map left: (enemy) */
    PORT_VERDOT_ENEMY_HURT,        /* an enemy lost HP to anything: (enemy, damage, killed, by the player's weapon) */
    PORT_VERDOT_MAGIC_CAST,        /* the player cast magic, a spell or a weapon's: (its row of param/magic.prm) */
    PORT_VERDOT_MAGIC_HIT,         /* the player's magic hurt an enemy: (row, enemy, damage, killed); before ENEMY_HURT */
    PORT_VERDOT_OBJECT_USED,       /* the player uses a map object (the use button at it): (object); asked: whether the
                                      game does what it does with it too, 1 or 0 */
    PORT_VERDOT_OBJECT_SIGNALLED,  /* the game signalled it (a switch, a trigger, a map script): (object, signal) */
    PORT_VERDOT_OBJECT_STRUCK,     /* the player's weapon or magic struck it: (object, the magic's row, -1: the weapon) */
    PORT_VERDOT_CREATURE_THINK,    /* one of a kind whose script thinks is free to act, this frame: (enemy)
                                      (game/verdot_creature.h) */
    /* Asked before the game does it (port_verdot_ask): the answer is what it does */
    PORT_VERDOT_ENEMY_HURTING,     /* the player's weapon or magic is about to hurt an enemy: (enemy, damage, by the
                                      weapon, the magic's row or -1); the damage */
    PORT_VERDOT_PLAYER_HURTING,    /* the player is about to be hurt: (damage, the enemy or -1); the damage */
    PORT_VERDOT_MAGIC_CASTING,     /* the player is about to cast: (row, MP it takes); the MP, below 0: not cast */
    PORT_VERDOT_ITEM_USING,        /* the player is about to use a carried item: (item, 1 when the game uses it up);
                                      a PortVerdotUse */
    PORT_VERDOT_ENEMY_USED,        /* the player uses an enemy or one of the game's people: (enemy, 1 when it has words
                                      of the game's); whether it says them, 1 or 0 */
    PORT_VERDOT_ITEM_PICKED_UP,    /* the player picked up an item lying about or in a chest: (item) */
    PORT_VERDOT_TALK_ANSWERED,     /* a mod's talk was closed (game/verdot_talk.h): (the choice from 0, -1 none) */
    PORT_VERDOT_CREATURE_DIED,     /* an enemy has no HP left and no blow was told that took them, as one of a script's or
                                      the game's: (enemy), before CREATURE_GONE */
    PORT_VERDOT_BUTTON_PRESSED,    /* the button a mod's menu held the game for (game/verdot_button.h): (up, down, left, right, accept, back
                                      from 0) */
    PORT_VERDOT_EVENT_COUNT
} PortVerdotEvent;

/* Tells the scripts; nothing when none run. args as the event's line above says (enemy: port_verdot_enemy_handle's;
   object: its map * PORT_MODS_OBJECT_ROWS + its row, port/mods.h). */
void port_verdot_event(PortVerdotEvent event, const int64_t *args, int count);

typedef enum { PORT_VERDOT_USE_KEPT, PORT_VERDOT_USE_USED_UP, PORT_VERDOT_USE_REFUSED } PortVerdotUse;

/* The same for one the scripts may answer: the last mod's answer, `otherwise` when no scripts run or none changes it */
int64_t port_verdot_ask(PortVerdotEvent event, const int64_t *args, int count, int64_t otherwise);

/* ---- The game's side: what the scripts may ask of it --------------------------------------------------------- */

typedef enum {
    PORT_VERDOT_NIL,
    PORT_VERDOT_BOOL,
    PORT_VERDOT_INT,
    PORT_VERDOT_FLOAT,
    PORT_VERDOT_TEXT,
    PORT_VERDOT_VECTOR3, /* a place in metres, Y up (Verdot's map space) */
} PortVerdotType;

typedef struct {
    int64_t number;      /* BOOL, INT */
    double real;         /* FLOAT */
    const char *text;    /* TEXT, UTF-8: good during the call */
    PortVerdotType type; /* which of these it is */
    float vector[3];     /* VECTOR3 */
} PortVerdotValue;

/* One thing a script may ask ("player_heal"): args checked by the function; a result, or PORT_VERDOT_NIL. When the
   arguments are wrong it gives the problem, which the script sees as an error, else NULL. */
typedef struct {
    const char *name;
    const char *(*call)(const PortVerdotValue *args, int count, PortVerdotValue *result);
} PortVerdotFunction;

/* The game's functions for scripts, a table for each part of it (game/verdot_*.c); a table ends in {NULL, NULL}, and the
   list of tables in NULL */
extern const PortVerdotFunction *const port_verdot_function_tables[];

/* ---- The program's side --------------------------------------------------------------------------------------- */

/* (any thread) 1 when a mod's folder has scripts: a .gd file anywhere in it */
int port_verdot_folder_has_scripts(const char *mod_folder);

/* (any thread) 1 when it has a story.json, which the scripts' engine tells and is no code of the mod's */
int port_verdot_folder_has_story(const char *mod_folder);

/* After port_mods_open: makes the scripts' project, loads the library and starts the mods' scripts. 1: scripts run; 0:
   none (no mod on has scripts, or the library or a script could not start: the log says) */
int port_verdot_start(void);
/* (for the save's mod section) each mod's `save` dictionary: {"<mod>": {...}}, JSON, malloc'd ("": none has one); NULL:
   no scripts run, and what the save had stays */
char *port_verdot_save_json(void);
/* (after a save is read) what port_verdot_save_json gave then, NULL: nothing kept; the scripts then hear LOADED */
void port_verdot_load_json(const char *json);
/* (before port_verdot_start; --verdot-watch, which Verdot's Play Here gives) once a second, look for mods' scripts
   changed on disk, and when there are, copy and reload them all */
void port_verdot_watch_scripts(void);
/* (each frame) the options' volumes for the mods' own sounds and music, 0 to 127 */
void port_verdot_set_volumes(int sounds, int music);
/* At exit */
void port_verdot_stop(void);

#ifdef __cplusplus
}
#endif

#endif
