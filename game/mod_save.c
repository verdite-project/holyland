/* mod_save.c: PC-only (game/mod_save.h). A map of a mod's own has the rows of its number in the tables of
   save/save_state.c while the game runs. Where the disc has a map of that number too, that map's rows wait in
   disc_rows, and trade places with the mod's while the image is written. The mods' items are past the rows the image
   has (game/content.h); where one is held, or lies in a map, the image has nothing there instead. */
#include <string.h>

#include "common.h"
#include "core/game.h"
#include "map/map.h"
#include "player/player.h"
#include "port/mod_save.h"
#include "content.h"
#include "mod_magic.h"
#include "mod_save.h"

#define MAPS 0x80
#define FIRST_MAP 0x63 /* where the game begins, and its header's start_position and start_heading */
#define FIRST_X (-4390.0f)
#define FIRST_Y 10.0f
#define FIRST_Z (-12733.0f)
#define FIRST_HEADING (-0.785398f)

extern u8 map_visited_flags[MAPS / 8];
extern u8 map_script_flags[MAPS][0x40];
extern u8 map_entry_flags[MAPS][0x100];
extern u8 map_entry_counters[MAPS][0x40];
extern u8 map_item_pickup_counts[MAPS][0x40];
extern u8 dropped_item_records[MAPS][0x140];
extern u8 map_object_marks[MAPS][0xA0];
extern s32 saved_map_tag;
extern PlayerState player_state;
extern MapSlot map_slots[2];
extern int current_map_slot;
const char *Quick_WhyNotInPlay(void); /* game/quicksave.c */

extern TriggerItemRecord trigger_items[TRIGGER_ITEM_RECORD_COUNT];
extern u8 item_counts[ITEM_ROOM];

#define DROPPED_IN_MAP 16
#define SHORTCUT_ITEM 1 /* PlayerState.shortcut_type */

_Static_assert(sizeof(DroppedItemRecord) == PORT_MOD_SAVE_RECORD, "a save's dropped item is not the game's");

static DroppedItemRecord *dropped_in(int map, int row) {
    return &((DroppedItemRecord *)dropped_item_records[map])[row];
}

static PortModMapState disc_rows[MAPS];
static PortModPlace disc_place; /* where the player last stood in a map of the disc's */
static PortModPlace place_held; /* where they are, while the image is written with disc_place */
static int place_is_held;

static void get_rows(int map, PortModMapState *rows) {
    rows->visited = map_visited_flags[map / 8] >> (map % 8) & 1;
    memcpy(rows->script_flags, map_script_flags[map], sizeof(rows->script_flags));
    memcpy(rows->object_flags, map_entry_flags[map], sizeof(rows->object_flags));
    memcpy(rows->death_counts, map_entry_counters[map], sizeof(rows->death_counts));
    memcpy(rows->pickup_counts, map_item_pickup_counts[map], sizeof(rows->pickup_counts));
    memcpy(rows->dropped_items, dropped_item_records[map], sizeof(rows->dropped_items));
    memcpy(rows->object_marks, map_object_marks[map], sizeof(rows->object_marks));
}

static void set_rows(int map, const PortModMapState *rows) {
    map_visited_flags[map / 8] &= (u8)~(1 << (map % 8));
    map_visited_flags[map / 8] |= (u8)((rows->visited & 1) << (map % 8));
    memcpy(map_script_flags[map], rows->script_flags, sizeof(rows->script_flags));
    memcpy(map_entry_flags[map], rows->object_flags, sizeof(rows->object_flags));
    memcpy(map_entry_counters[map], rows->death_counts, sizeof(rows->death_counts));
    memcpy(map_item_pickup_counts[map], rows->pickup_counts, sizeof(rows->pickup_counts));
    memcpy(dropped_item_records[map], rows->dropped_items, sizeof(rows->dropped_items));
    memcpy(map_object_marks[map], rows->object_marks, sizeof(rows->object_marks));
}

static void swap_with_disc_rows(int map) {
    PortModMapState now;

    get_rows(map, &now);
    set_rows(map, &disc_rows[map]);
    disc_rows[map] = now;
}

/* ---- Items held and lying about ---- */

static const u8 empty_worn[8] = {
    ITEM_WORN_INDEX(ITEM_SHIELD_NONE), ITEM_WORN_INDEX(ITEM_HELM_NONE), ITEM_WORN_INDEX(ITEM_ARMOR_NONE),
    ITEM_WORN_INDEX(ITEM_GAUNTLET_NONE), ITEM_WORN_INDEX(ITEM_BOOT_NONE), ITEM_WORN_INDEX(ITEM_RING_NONE),
    ITEM_WORN_INDEX(ITEM_BRACELET_NONE), ITEM_WORN_INDEX(ITEM_AMULET_NONE),
};

/* What was taken out of the game while the image is written */
static int held_items[PORT_MOD_HELD_COUNT]; /* 0: nothing was */
static PortModLyingItem lying_items[MAPS * DROPPED_IN_MAP + TRIGGER_ITEM_RECORD_COUNT];
static u8 lying_at[MAPS * DROPPED_IN_MAP + TRIGGER_ITEM_RECORD_COUNT]; /* the row each came from */
static int lying_count;

static int held(PortModHeld where) {
    switch (where) {
    case PORT_MOD_HELD_SPELL:
        return player_state.equipped_magic;
    case PORT_MOD_HELD_WEAPON:
        return ITEM_WEAPON_FIRST + player_state.weapon;
    case PORT_MOD_HELD_SHORTCUT:
        return player_state.shortcut_type == SHORTCUT_ITEM ? player_state.shortcut : 0;
    default:
        return ITEM_WORN_FIRST + player_state.equipment[where - PORT_MOD_HELD_SHIELD];
    }
}

static void hold(PortModHeld where, int item) {
    switch (where) {
    case PORT_MOD_HELD_SPELL:
        player_state.equipped_magic = item;
        break;
    case PORT_MOD_HELD_WEAPON:
        player_state.weapon = ITEM_WEAPON_INDEX(item);
        break;
    case PORT_MOD_HELD_SHORTCUT:
        player_state.shortcut_type = item != 0 ? SHORTCUT_ITEM : 0;
        player_state.shortcut = item;
        break;
    default:
        player_state.equipment[where - PORT_MOD_HELD_SHIELD] = ITEM_WORN_INDEX(item);
        break;
    }
}

static int empty_of(PortModHeld where) {
    return where == PORT_MOD_HELD_WEAPON     ? ITEM_WEAPON_FIRST
           : where == PORT_MOD_HELD_SHORTCUT || where == PORT_MOD_HELD_SPELL ? 0
                                             : ITEM_WORN_FIRST + empty_worn[where - PORT_MOD_HELD_SHIELD];
}

static int may_hold(PortModHeld where, int item) {
    int kind = where == PORT_MOD_HELD_WEAPON     ? ITEM_KIND_WEAPON
               : where == PORT_MOD_HELD_SHORTCUT ? ITEM_KIND_CARRIED
                                                 : ITEM_KIND_SHIELD + (where - PORT_MOD_HELD_SHIELD);

    return where == PORT_MOD_HELD_SPELL ? ModMagic_IsLearned(item) : item >= ITEM_COUNT && Item_Kind(item) == kind;
}

static int is_mods(PortModHeld where, int item) {
    return where == PORT_MOD_HELD_SPELL ? ModMagic_Is(item) : item >= ITEM_COUNT;
}

static void put_held_items(void) {
    int where;

    for (where = 0; where < PORT_MOD_HELD_COUNT; where++) {
        held_items[where] = is_mods((PortModHeld)where, held((PortModHeld)where)) ? held((PortModHeld)where) : 0;
        if (held_items[where] != 0) {
            port_mod_save_put_held((PortModHeld)where, held_items[where]);
            hold((PortModHeld)where, empty_of((PortModHeld)where));
        }
    }
}

static void put_lying(int map, int trigger, int item, int row, const void *record) {
    PortModLyingItem *lying = &lying_items[lying_count];

    memset(lying, 0, sizeof(*lying));
    lying->map = map;
    lying->item = item;
    lying->trigger = trigger;
    if (record != NULL) {
        memcpy(lying->record, record, sizeof(lying->record));
        ((DroppedItemRecord *)lying->record)->item = 0;
    }
    lying_at[lying_count++] = (u8)row;
    port_mod_save_put_lying(lying);
}

static void put_lying_items(void) {
    int map, row;

    lying_count = 0;
    for (map = 0; map < MAPS; map++) {
        for (row = 0; row < DROPPED_IN_MAP; row++) {
            DroppedItemRecord *record = dropped_in(map, row);

            if (record->used && record->item >= ITEM_COUNT) {
                put_lying(map, -1, record->item, row, record);
                memset(record, 0, sizeof(*record));
            }
        }
    }
    for (row = 0; row < TRIGGER_ITEM_RECORD_COUNT; row++) {
        TriggerItemRecord *record = &trigger_items[row];

        if (record->item != 0 && (record->item >= ITEM_COUNT || port_mod_save_is_mods_map(record->map_tag))) {
            put_lying(record->map_tag, record->trigger_id, record->item, row, NULL);
            memset(record, 0, sizeof(*record));
        }
    }
}

static void put_items(void) {
    s32 item;

    for (item = ITEM_COUNT; item < Item_Limit(); item++) {
        PortModItemState state = Content_Item(item);

        port_mod_save_put_item(item, memcmp(&state, Content_NewItem(item), sizeof(state)) != 0 ? &state : NULL);
    }
}

static void put_magic(void) {
    s32 row;

    for (row = GAME_SPELLS; row < ModMagic_Limit(); row++) {
        if (ModMagic_Is(row)) {
            port_mod_save_put_magic(row, ModMagic_IsLearned(row));
        }
    }
}

static void take_magic(void) {
    s32 row;

    ModMagic_ForgetAll();
    for (row = GAME_SPELLS; row < ModMagic_Limit(); row++) {
        if (port_mod_save_knows_magic(row)) {
            ModMagic_Learn(row);
        }
    }
}

static void lay(const PortModLyingItem *lying, int row) {
    if (lying->trigger >= 0) {
        trigger_items[row].map_tag = lying->map;
        trigger_items[row].trigger_id = lying->trigger;
        trigger_items[row].item = lying->item;
    } else {
        memcpy(dropped_in(lying->map, row), lying->record, sizeof(lying->record));
        dropped_in(lying->map, row)->item = lying->item;
    }
}

/* A row nothing is in, -1: there is none */
static int free_row(const PortModLyingItem *lying) {
    int row;

    if (lying->trigger >= 0) {
        for (row = 0; row < TRIGGER_ITEM_RECORD_COUNT; row++) {
            if (trigger_items[row].item == 0 && trigger_items[row].map_tag == 0) {
                return row;
            }
        }
        return -1;
    }
    for (row = 0; row < DROPPED_IN_MAP; row++) {
        if (!dropped_in(lying->map, row)->used) {
            return row;
        }
    }
    return -1;
}

static void take_items(void) {
    PortModLyingItem lying;
    int i;
    s32 item;

    for (item = ITEM_COUNT; item < Item_Limit(); item++) {
        PortModItemState state;

        Content_SetItem(item, port_mod_save_get_item(item, &state) ? &state : Content_NewItem(item));
    }
    for (i = 0; i < PORT_MOD_HELD_COUNT; i++) {
        item = port_mod_save_get_held((PortModHeld)i);
        if (may_hold((PortModHeld)i, item)) {
            hold((PortModHeld)i, item);
        }
    }
    for (i = 0; port_mod_save_get_lying(i, &lying); i++) {
        int row = free_row(&lying);

        if (row >= 0) {
            lay(&lying, row);
        } else if (item_counts[lying.item] < 99) { /* (its place was taken while its mod was away) */
            item_counts[lying.item]++;
        }
    }
}

static PortModPlace player_place(int map) {
    PortModPlace place = {map,
                          {player_state.position.x, player_state.position.y, player_state.position.z},
                          {player_state.rotation.x, player_state.rotation.y, player_state.rotation.z}};

    return place;
}

static void put_player(const PortModPlace *place) {
    player_state.position.x = place->position[0];
    player_state.position.y = place->position[1];
    player_state.position.z = place->position[2];
    player_state.rotation.x = place->rotation[0];
    player_state.rotation.y = place->rotation[1];
    player_state.rotation.z = place->rotation[2];
}

void ModSave_NewGame(void) {
    static const PortModPlace first = {FIRST_MAP, {FIRST_X, FIRST_Y, FIRST_Z}, {0.0f, FIRST_HEADING, 0.0f}};

    memset(disc_rows, 0, sizeof(disc_rows));
    disc_place = first;
    place_is_held = 0;
    port_mod_save_new_game();
}

void ModSave_BeforeWrite(void) {
    MapSlot *slot = &map_slots[current_map_slot];
    int map;

    port_mod_save_begin();
    put_items();
    put_magic();
    put_held_items();
    put_lying_items();
    if (port_mod_save_is_mods_map(slot->tag)) {
        place_held = player_place(slot->tag);
        place_is_held = 1;
        port_mod_save_put_place(&place_held);
        put_player(&disc_place);
        slot->tag = (u8)disc_place.map;
    }
    for (map = 0; map < MAPS; map++) {
        if (port_mod_save_is_mods_map(map)) {
            swap_with_disc_rows(map);
            port_mod_save_put_map(map, &disc_rows[map]);
        }
    }
    port_mod_save_done();
}

void ModSave_AfterWrite(void) {
    int map, i;

    for (map = 0; map < MAPS; map++) {
        if (port_mod_save_is_mods_map(map)) {
            swap_with_disc_rows(map);
        }
    }
    if (place_is_held) {
        place_is_held = 0;
        put_player(&place_held);
        map_slots[current_map_slot].tag = (u8)place_held.map;
    }
    for (i = 0; i < PORT_MOD_HELD_COUNT; i++) {
        if (held_items[i] != 0) {
            hold((PortModHeld)i, held_items[i]);
        }
    }
    for (i = 0; i < lying_count; i++) {
        lay(&lying_items[i], lying_at[i]);
    }
}

void ModSave_AfterRead(void) {
    PortModPlace place;
    int map;

    port_mod_save_take();
    disc_place = player_place(saved_map_tag);
    for (map = 0; map < MAPS; map++) {
        if (port_mod_save_is_mods_map(map)) {
            PortModMapState rows;

            get_rows(map, &disc_rows[map]);
            port_mod_save_get_map(map, &rows);
            set_rows(map, &rows);
        }
    }
    take_magic(); /* (before what is in hand) */
    take_items();
    if (port_mod_save_get_place(&place)) {
        saved_map_tag = place.map;
        put_player(&place);
    }
}

void ModSave_Poll(void) {
    const MapSlot *slot = &map_slots[current_map_slot];

    if (!port_mod_save_is_mods_map(slot->tag) && Quick_WhyNotInPlay() == NULL) {
        disc_place = player_place(slot->tag);
    }
}
