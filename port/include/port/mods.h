/* Mods (port/platform/mods.c): folders of replacement game files and text, read at start.

   Each folder in the mods folder (<data folder>/mods, or --mods DIR; --mods none: no mods) is one mod,
   applied in name order but after those its mod.json "needs" or comes "after", so a later mod wins where two change
   the same thing:

     <mod>/files/<member>   a whole member of KF4.DAT, by its name in the archive ("font.txc",
                            "param/item_nam.prm", "msg/m0010.tm2")
     <mod>/text.json        text in place of the game's own:
                              { "messages": { "<id>": "text", ... },   font.txc, by message id
                                "items":    { "<number>": "name", ... }, param/item_nam.prm
                                "spells":   { "<record>": "name", ... } } param/magic.prm
                            Text is UTF-8 in the US font: printable ASCII, "\n" for a new line, and
                            {num3} (a number argument, 3 digits) as in the game's own messages.

     <mod>/maps/NNN.json    changes to a map (port/map_file/map_changes.h)
     <mod>/maps/NNN/        a map of its own: map.json and map.glb (port/map_file/custom_map.h)
     <mod>/content.json     items of its own, changes to the game's, shops (port/content.h)
     <mod>/mod.json's "start": { "map": NNN }   where a new game starts, instead of the game's own opening
     <mod>/.../NAME.gd, mod.json's "script"   scripts (port/verdot.h): code, so the mod starts off, as one with a plugin
     <mod>/story.json                         what happens and who says what, without code (docs/port/MOD_STORIES.md)

   The new files are kept in memory and the disc reads them in place of the disc's (port_disc_replace_member).
   A mod folder whose name starts with "." or "_" is skipped (a quick way to turn one off). */
#ifndef PORT_MODS_H
#define PORT_MODS_H

#include <stddef.h>
#include <stdint.h>

/* ---- The mod list ------------------------------------------------------------------------------------

   A mod may describe itself in <mod>/mod.json (modding/include/holyland_mod.h has the format): its name, version,
   author, description, the API it needs, its plugin for each system, its settings and its keys. A mod without one
   is a data mod named by its folder.

   The player turns each mod on or off on the player menu's Mods page (settings.json's "mod_list": {"<mod>": {"on":
   true, "settings": {"<key>": 1}}}); a mod is on by default unless it has a plugin. On and off take effect at the
   next start: the files and text are applied, and plugins loaded, once. */

#define PORT_MOD_GAME "holyland"   /* mod.json's "game", which Verdot writes; a mod without one is for Holyland */
#define PORT_MOD_SETTINGS 16
#define PORT_MOD_KEYS 8
#define PORT_MOD_CHOICES 8
#define PORT_MOD_LINKS 8          /* mods one "needs", and comes "after" */

typedef enum { PORT_MOD_TOGGLE, PORT_MOD_CHOICE, PORT_MOD_NUMBER } PortModSettingType;

typedef struct {
    char key[48];
    char label[96];
    char help[320];
    PortModSettingType type;
    int value, fallback;      /* now, and mod.json's "default" */
    int min, max, step;       /* a number's */
    int choice_count;         /* a choice's */
    char choices[PORT_MOD_CHOICES][48];
} PortModSetting;

typedef struct {
    char key[48];
    char label[96];
    int action;               /* its PortAction (ACTION_MOD_FIRST ...), -1 none left */
} PortModKey;

typedef struct {
    char id[64];              /* the folder's name */
    char folder[1024];        /* its path */
    char name[128];           /* mod.json's "name", else the id */
    char version[32];
    char author[128];
    char description[640];
    int api;                  /* the API major it needs, 0 none (a data mod) */
    char plugin[1100];        /* its plugin for this system, "" none */
    int has_plugin;           /* it names a plugin for some system */
    int other_game;           /* its mod.json's "game" is not PORT_MOD_GAME: it is never applied */
    int has_scripts;          /* it has scripts (port/verdot.h): code, as a plugin is */
    int has_story;            /* it has a story.json, which the scripts' engine tells (port/verdot.h); no code */
    char script[256];         /* mod.json's "script": its main script, a path in its folder; "" none */
    int on;                   /* the player's choice (or the default) */
    int applied;              /* on at this start: its files and text applied, its plugin loaded if any */
    int start_map;            /* mod.json's "start": { "map": NNN }, -1 none */
    int need_count, after_count;
    char needs[PORT_MOD_LINKS][64];  /* mod.json's "needs": mods that must be on for it to be applied */
    char after[PORT_MOD_LINKS][64];  /* "after": mods applied before it when they are there */
    char missing[64];         /* on but not applied at this start: a mod it needs is not on, or not there; "" */
    int removed;              /* marked to be deleted at the next start (port_mods_set_removed) */
    int update_waiting;       /* a newer one installed this run takes its place at the next start */
    int setting_count;
    PortModSetting settings[PORT_MOD_SETTINGS];
    int key_count;
    PortModKey keys[PORT_MOD_KEYS];
} PortMod;

/* Reads the mods folder's mod.json files (folder as port_mods_open's) and gives the mods' keys their actions. Before
   port_settings_load, which then reads the player's choices (port_mods_settings_read) and key bindings. */
void port_mods_scan(const char *folder);
int port_mods_count(void);
PortMod *port_mods_get(int index);
PortMod *port_mods_by_id(const char *id);

/* The mods folder read at this start ("" when there is none: --mods none) */
const char *port_mods_folder(void);

/* A mod installed into the mods folder while Holyland runs (port/include/port/mods_install.h): added to the list, on,
   applied from the next start; an update of one in the list marks it update_waiting. The mod, or NULL. */
PortMod *port_mods_installed(const char *id);

/* The mod marked to be deleted at the next start (removed 1) or kept (0); 0 when the mark could not be changed */
int port_mods_set_removed(PortMod *mod, int removed);

/* (port/overlay/settings.c) settings.json's "mod_list" read and written */
void port_mods_settings_read(const void *mod_list);
void port_mods_settings_write(void *mod_list);

/* Applies the mods in folder (NULL: <data folder>/mods; "none": none) that are on: their files and text. After
   port_disc_open. (Scans first if port_mods_scan was not called.) */
void port_mods_open(const char *folder);

/* Every mod in folder on, whatever the settings say: for --check-maps, which makes what the mods' files make and runs
   none of their code (a mod with scripts or a plugin starts off). Before port_mods_open. */
void port_mods_turn_all_on(const char *folder);

/* The map a new game starts on, at that map's own start place, when a mod says so ("start" in its mod.json; the last
   mod's is used), -1: the game's own */
int port_mods_start_map(void);

/* How many of the mods' maps, changes to maps and links were left out at this start; the log says why
   (--check-maps, which the map editor runs) */
int port_mods_map_problems(void);

/* The mod (its id) that made map `map` whole (maps/NNN/), NULL: it is the disc's, or there is none */
const char *port_mods_map_mod(int map);

/* The title a mod gave a map it made or replaced whole (maps/NNN/map.json), NULL: none */
const char *port_mods_map_title(int map);

/* Map objects' scripts: an object's "behaviour" in a mod's maps/NNN.json or maps/NNN/map.json (port/verdot.h). An
   object's number is its map's times PORT_MODS_OBJECT_ROWS, and its row in the map's objects. After port_mods_open
   they do not change, and any thread may ask. */
#define PORT_MODS_OBJECT_ROWS 512 /* (the game's room for a map's objects) */
int port_mods_object_limit(void);                   /* the numbers are below it */
const char *port_mods_object_behaviour(int number); /* "<mod>/<path in its folder>", NULL: none */

/* The path of `file` in the last applied mod that has it ("journal.json"), NULL when none has: for a mod's own
   data that is not a game file. The path is good until the next call. */
const char *port_mods_find(const char *file);

/* The path of `file` for a game file `member`'s mod: in the last applied mod that has files/<member>, when one has
   (NULL if that mod has no `file`), else as port_mods_find. A finer sign picture is the one made with the game's
   picture in use: a mod's signs/m0034.png with its own files/msg/m0034.tm2, or with the disc's when it has none. */
const char *port_mods_find_with(const char *file, const char *member);

/* 1 when the mod folder of that name ("kf4-retranslation") was applied (not skipped, not missing) */
int port_mods_active(const char *name);

/* Two applied mods that change the same game files, text or fields of the game's items (content.json's "changes"): the
   later one's are used, the earlier one's are not (port_mods_open logs each file and field: "[mods]   msg/m0034.tm2
   is used, not the copy from better-signs") */
typedef struct {
    char other[64];       /* the other mod's id */
    int wins;             /* 1: this mod's are used (it comes later in name order), 0: the other's */
    int files;            /* game files both replace */
    int texts;            /* messages, item names and spell names both change */
    char example[128];    /* the first of those files, "" when only text */
    int item_fields;      /* fields of the game's items both change */
} PortModOverlap;

/* The mods that `mod_id` overlaps with, up to `max` of them: how many (any thread; complete once port_mods_open
   is done) */
int port_mods_overlaps(const char *mod_id, PortModOverlap *out, int max);

/* ---- The parts, for tests ---------------------------------------------------------------------------- */

/* Encodes UTF-8 text in the game's text code (16-bit: 0x08xx a Latin character, 0x8000 a new line,
   0x2n00 {numN}), up to max codes, with no end mark; returns the codes written. Characters the US font lacks
   become '?', a few typographic ones their ASCII look-alikes ('...' for an ellipsis). *unknown, when not
   NULL, counts the characters that became '?'. */
int mods_encode_text(const char *text, uint16_t *out, int max, int *unknown);

/* font.txc with messages[id] (NULL: the original's) for ids below count; a new allocation in *out_size bytes,
   or NULL when the original is not a message table. */
unsigned char *mods_build_messages(const unsigned char *original, size_t size, char *const *messages, int count,
                                   size_t *out_size);

/* Writes names into fixed-size records: names[n] (NULL: unchanged) into record n's first name_words 16-bit
   words, an end mark included (so a name keeps at most name_words - 1 characters; longer ones are cut and
   counted in *cut). */
void mods_put_names(unsigned char *records, size_t size, size_t record_size, int name_words, char *const *names,
                    int count, int *cut);

#endif
