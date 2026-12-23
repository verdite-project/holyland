/* content.c: PC-only (game/content.h). The kinds are worked out once, as the item tables are read, into a table of the
   game's: a save state then has them with the rest. */
#include <string.h>

#include "common.h"
#include "core/game.h"
#include "effect/effect.h"
#include "item/item.h"
#include "map/map.h"
#include "player/player.h"
#include "ui/menu.h"
#include "ui/message.h"
#include "port/content.h"
#include "content.h"

extern LevelDef item_name_defs[ITEM_ROOM];
extern ItemCommonDef item_common_defs[ITEM_ROOM];
extern PlayerItemDef weapon_defs[ITEM_WEAPON_ROOM];
extern LevelRecordDef worn_defs[ITEM_WORN_ROOM];
extern LevelRecord weapon_level_records[ITEM_WEAPON_ROOM];
extern LevelRecord worn_item_level_records[ITEM_WORN_ROOM];
extern DefinitionByteSet item_counts, trade_stock_1, trade_stock_2, trade_stock_3, trade_stock_4, trade_stock_5;
extern TradeValue trade_values_1[], trade_values_2[], trade_values_3[], trade_values_4[], trade_values_5[];
extern MenuItem common_item_entries[], weapon_entries[], shield_entries[], helm_entries[], armor_entries[];
extern MenuItem gauntlet_entries[], boot_entries[], ring_entries[], bracelet_entries[], amulet_entries[];
extern MenuItem all_item_entries[ITEM_ROOM], shortcut_entries[];

_Static_assert(ITEM_ROOM == PORT_CONTENT_ITEM_ROOM && ITEM_COUNT == PORT_CONTENT_DISC_ITEMS, "two sizes for the items");
_Static_assert(FX_TABLE_ROOM == PORT_CONTENT_MAGIC_ROOM, "two sizes for the magic");

/* The runs of the game's own items, and the entries of each run's ring */
static const struct {
    s16 first;
    s8 kind;
    MenuItem *entries;
} runs[] = {
    {ITEM_AMULET_NONE, ITEM_KIND_AMULET, amulet_entries},
    {ITEM_BRACELET_NONE, ITEM_KIND_BRACELET, bracelet_entries},
    {ITEM_RING_NONE, ITEM_KIND_RING, ring_entries},
    {ITEM_BOOT_NONE, ITEM_KIND_BOOT, boot_entries},
    {ITEM_GAUNTLET_NONE, ITEM_KIND_GAUNTLET, gauntlet_entries},
    {ITEM_ARMOR_NONE, ITEM_KIND_ARMOR, armor_entries},
    {ITEM_HELM_NONE, ITEM_KIND_HELM, helm_entries},
    {ITEM_SHIELD_NONE, ITEM_KIND_SHIELD, shield_entries},
    {ITEM_WEAPON_FIRST, ITEM_KIND_WEAPON, weapon_entries},
    {0, ITEM_KIND_CARRIED, common_item_entries},
};

static MenuItem mods_entries[ITEM_ROOM - ITEM_COUNT];          /* in the ring of their own kind */
static MenuItem mods_shortcut_entries[ITEM_ROOM - ITEM_COUNT]; /* the carried ones, in the shortcuts' */

/* ---- What an item is ---------------------------------------------------------------------------------------- */

static int run_of(s32 disc_item) {
    int i = 0;

    while (disc_item < runs[i].first) {
        i++;
    }
    return i;
}

int Item_Kind(s32 item) {
    int like = item >= 0 && item < ITEM_COUNT ? item : port_content_item_like(item);

    return like < 0 ? ITEM_KIND_NONE : runs[run_of(like)].kind;
}

int Item_IsWeapon(s32 item) {
    return Item_Kind(item) == ITEM_KIND_WEAPON;
}

int Item_IsWorn(s32 item) {
    int kind = Item_Kind(item);

    return kind >= ITEM_KIND_SHIELD && kind <= ITEM_KIND_AMULET;
}

int Item_IsEquipment(s32 item) {
    return Item_IsWeapon(item) || Item_IsWorn(item);
}

s32 Item_Limit(void) {
    return port_content_item_limit();
}

s32 Item_TextNumber(s32 item) {
    return item < ITEM_COUNT ? MSG_ITEM_TEXT_FIRST + item : port_content_item_text(item);
}

s32 Item_SoundNumber(s32 weapon) {
    int like = port_content_item_like(weapon + ITEM_WEAPON_FIRST);

    return like < 0 ? weapon : like - ITEM_WEAPON_FIRST;
}

/* ---- The menus' entries ------------------------------------------------------------------------------------- */

static void *definition_of(s32 item) {
    if (Item_IsWeapon(item)) {
        return &weapon_defs[ITEM_WEAPON_INDEX(item)];
    }
    if (Item_IsWorn(item)) {
        return &worn_defs[ITEM_WORN_INDEX(item)];
    }
    return &item_common_defs[item];
}

static void set_entry(MenuItem *entry, s32 item, int group) {
    entry->definition = definition_of(item);
    entry->item_number = item;
    entry->group = group;
}

void Item_SetUpEntries(void) {
    s32 item;

    for (item = ITEM_COUNT; item < Item_Limit(); item++) {
        int kind = Item_Kind(item);

        set_entry(&mods_entries[item - ITEM_COUNT], item, kind);
        set_entry(&mods_shortcut_entries[item - ITEM_COUNT], item, kind);
        set_entry(&all_item_entries[item], item, kind == ITEM_KIND_CARRIED ? 12 : kind); /* (12: as Menu_Init has them there) */
    }
}

MenuItem *Item_RowEntry(s32 item) {
    int run;

    if (item >= ITEM_COUNT) {
        return &mods_entries[item - ITEM_COUNT];
    }
    run = run_of(item);
    return &runs[run].entries[item - runs[run].first];
}

MenuItem *Item_ShortcutEntry(s32 item) {
    return item >= ITEM_COUNT ? &mods_shortcut_entries[item - ITEM_COUNT] : &shortcut_entries[item];
}

/* ---- A game's progress -------------------------------------------------------------------------------------- */

static TradeValue *const shop_values[PORT_CONTENT_SHOPS] = {trade_values_1, trade_values_2, trade_values_3, trade_values_4, trade_values_5};
static DefinitionByteSet *const shop_stock[PORT_CONTENT_SHOPS] = {&trade_stock_1, &trade_stock_2, &trade_stock_3, &trade_stock_4, &trade_stock_5};
static PortModItemState new_items[ITEM_ROOM - ITEM_COUNT];

_Static_assert(sizeof(LevelRecord) == PORT_MOD_SAVE_LEVEL && PORT_MOD_SAVE_SHOPS == PORT_CONTENT_SHOPS, "a save's item is not the game's");

static LevelRecord *level_record(s32 item) { /* NULL: it is only carried */
    if (item < ITEM_COUNT) {
        return NULL;
    }
    if (Item_IsWeapon(item)) {
        return &weapon_level_records[ITEM_WEAPON_INDEX(item)];
    }
    return Item_IsWorn(item) ? &worn_item_level_records[ITEM_WORN_INDEX(item)] : NULL;
}

PortModItemState Content_Item(s32 item) {
    const LevelRecord *record = level_record(item);
    PortModItemState state = {item_counts.bytes[item]};
    int shop;

    for (shop = 0; shop < PORT_CONTENT_SHOPS; shop++) {
        state.shop_stock[shop] = shop_stock[shop]->bytes[item];
    }
    state.closed = !(item_name_defs[item].state & 1);
    if (record != NULL) {
        memcpy(state.level, record, sizeof(state.level));
    }
    return state;
}

void Content_SetItem(s32 item, const PortModItemState *state) {
    LevelRecord *record = level_record(item);
    int shop;

    item_counts.bytes[item] = state->count;
    for (shop = 0; shop < PORT_CONTENT_SHOPS; shop++) {
        shop_stock[shop]->bytes[item] = state->shop_stock[shop];
    }
    item_name_defs[item].state = !state->closed;
    if (record != NULL) {
        memcpy(record, state->level, sizeof(state->level));
    }
}

const PortModItemState *Content_NewItem(s32 item) {
    return &new_items[item - ITEM_COUNT];
}

/* The shops' lines: what they ask and pay, the game's own items' stock, and the mods' items' into new_items */
static void set_up_shops(void) {
    const PortShopLine *lines;
    int i, count = port_content_shop_lines(&lines);

    for (i = 0; i < count; i++) {
        const PortShopLine *line = &lines[i];
        TradeValue *value = &shop_values[line->shop][line->item];
        u8 *stock = line->item < ITEM_COUNT ? &shop_stock[line->shop]->bytes[line->item]
                                            : &new_items[line->item - ITEM_COUNT].shop_stock[line->shop];

        *stock = line->stock >= 0 ? line->stock : *stock;
        value->take_value = line->price >= 0 ? line->price : value->take_value;
        value->give_value = line->pays >= 0 ? line->pays : value->give_value;
    }
}

void Content_NewGame(void) {
    s32 item;

    memset(new_items, 0, sizeof(new_items));
    for (item = ITEM_COUNT; item < Item_Limit(); item++) {
        LevelRecord level = {{0}};

        level.level = item_name_defs[item].unk3C; /* (as Game_ResetProgress has it for the game's own) */
        if (Item_IsEquipment(item)) {
            memcpy(new_items[item - ITEM_COUNT].level, &level, sizeof(level));
        }
    }
    set_up_shops();
    for (item = ITEM_COUNT; item < Item_Limit(); item++) {
        Content_SetItem(item, Content_NewItem(item));
    }
}

void Content_TidyCounts(void) {
    s32 item;

    for (item = ITEM_COUNT; item < Item_Limit(); item++) {
        if (item_counts.bytes[item] >= 2 && (Item_IsEquipment(item) || (item_common_defs[item].flags >> 1 & 1))) {
            item_counts.bytes[item] = 1;
        }
    }
}
