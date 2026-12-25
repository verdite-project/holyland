/* The game's side of mods' items (game/content.c): every one of the game's own numbers answered as the arithmetic the
   game had, the mods' after the item each is like, their entries, a new game's state and the shops. The mods are made up. */
#include <stdio.h>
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

LevelDef item_name_defs[ITEM_ROOM];
ItemCommonDef item_common_defs[ITEM_ROOM];
PlayerItemDef weapon_defs[ITEM_WEAPON_ROOM];
LevelRecordDef worn_defs[ITEM_WORN_ROOM];
LevelRecord weapon_level_records[ITEM_WEAPON_ROOM];
LevelRecord worn_item_level_records[ITEM_WORN_ROOM];
DefinitionByteSet item_counts, trade_stock_1, trade_stock_2, trade_stock_3, trade_stock_4, trade_stock_5;
TradeValue trade_values_1[ITEM_ROOM], trade_values_2[ITEM_ROOM], trade_values_3[ITEM_ROOM], trade_values_4[ITEM_ROOM],
    trade_values_5[ITEM_ROOM];
MenuItem common_item_entries[150], weapon_entries[70], shield_entries[30], helm_entries[25], armor_entries[25];
MenuItem gauntlet_entries[25], boot_entries[25], ring_entries[10], bracelet_entries[10], amulet_entries[10];
MenuItem all_item_entries[ITEM_ROOM], shortcut_entries[241];

/* ---- The mods: one item like each of the game's, 380 of them ---- */
static int limit = ITEM_COUNT;
static const PortShopLine lines[] = {{1, 400, 3, 70, 7}, {1, 23, PORT_CONTENT_ENDLESS, 5, -1}, {1, 400, -1, 80, -1}};

int port_content_item_limit(void) {
    return limit;
}

int port_content_item_like(int item) {
    return item < 0 || item >= limit ? -1 : item % ITEM_COUNT;
}

int port_content_item_text(int item) {
    return item >= ITEM_COUNT ? 7000 + item : 0;
}

int port_content_shop_lines(const PortShopLine **out) {
    *out = lines;
    return limit > ITEM_COUNT ? 3 : 0;
}

static int failed, checked;

static void check(const char *what, int ok) {
    checked++;
    if (!ok) {
        failed++;
        printf("FAIL %s\n", what);
    }
}

/* as the game told them apart: MenuItem.group by the item's number (Menu_Init) */
static int kind_by_number(int item) {
    static const struct { int end, kind; } groups[] = {{150, 11}, {220, 0}, {250, 2}, {275, 3}, {300, 4},
                                                       {325, 5},  {350, 6}, {360, 7}, {370, 8}, {380, 9}};
    int i = 0;

    while (item >= groups[i].end) {
        i++;
    }
    return groups[i].kind;
}

static void kinds(void) {
    int item, right = 0, entries = 0;

    for (item = 0; item < limit; item++) {
        int kind = kind_by_number(item % ITEM_COUNT);

        right += Item_Kind(item) == kind && Item_IsWeapon(item) == (kind == 0) && Item_IsWorn(item) == (kind >= 2 && kind <= 9) &&
                 Item_IsEquipment(item) == (kind != 11);
    }
    check("every item's kind", right == limit);
    check("no item, no kind", Item_Kind(-1) == ITEM_KIND_NONE && Item_Kind(limit) == ITEM_KIND_NONE && !Item_IsWeapon(limit) && !Item_IsWorn(-1));
    for (item = 0; item < ITEM_COUNT; item++) {
        MenuItem *entry = Item_RowEntry(item);

        entries += entry == (item < 150   ? &common_item_entries[item]
                             : item < 220 ? &weapon_entries[item - 150]
                             : item < 250 ? &shield_entries[item - 220]
                             : item < 275 ? &helm_entries[item - 250]
                             : item < 300 ? &armor_entries[item - 275]
                             : item < 325 ? &gauntlet_entries[item - 300]
                             : item < 350 ? &boot_entries[item - 325]
                             : item < 360 ? &ring_entries[item - 350]
                             : item < 370 ? &bracelet_entries[item - 360]
                                          : &amulet_entries[item - 370]);
    }
    check("the game's entries", entries == ITEM_COUNT);
    check("a text", Item_TextNumber(23) == MSG_ITEM_TEXT_FIRST + 23 && Item_TextNumber(379) == MSG_ITEM_TEXT_FIRST + 379);
    check("a weapon's sounds", Item_SoundNumber(0) == 0 && Item_SoundNumber(69) == 69);
}

static void mods_items(void) {
    PortModItemState state;
    int item, right = 0;

    Item_SetUpEntries();
    for (item = ITEM_COUNT; item < limit; item++) {
        MenuItem *entry = Item_RowEntry(item);

        right += entry->item_number == item && entry->group == Item_Kind(item) && all_item_entries[item].item_number == item &&
                 entry->definition == (Item_IsWeapon(item) ? (void *)&weapon_defs[item - 150]
                                       : Item_IsWorn(item) ? (void *)&worn_defs[item - 220]
                                                           : (void *)&item_common_defs[item]);
    }
    check("every mod's item has its entry", right == limit - ITEM_COUNT);
    check("its text and sounds", Item_TextNumber(400) == 7400 && Item_SoundNumber(380 + 183 - 150) == 183 - 150);

    item_name_defs[540].unk3C = 60; /* (a weapon) */
    trade_stock_2.bytes[24] = 9;
    Content_NewGame();
    check("a new game's level", weapon_level_records[540 - 150].level == 60);
    check("a new game's stock", trade_stock_2.bytes[400] == 3 && trade_stock_2.bytes[23] == PORT_CONTENT_ENDLESS && trade_stock_2.bytes[24] == 9);
    check("the later line's price, the earlier's pay", trade_values_2[400].take_value == 80 && trade_values_2[400].give_value == 7);
    state = Content_Item(540);
    check("as it begins", memcmp(&state, Content_NewItem(540), sizeof(state)) == 0);
    item_counts.bytes[540] = 5;
    item_counts.bytes[400] = 5;
    Content_TidyCounts();
    check("one of a weapon, as many as there are of a herb", item_counts.bytes[540] == 1 && item_counts.bytes[400] == 5);
    state = Content_Item(540);
    check("not as it begins", memcmp(&state, Content_NewItem(540), sizeof(state)) != 0);
    Content_NewGame();
    Content_SetItem(540, &state);
    check("put back", item_counts.bytes[540] == 1 && item_counts.bytes[400] == 0 && weapon_level_records[540 - 150].level == 60);
}

int main(void) {
    kinds();
    limit = 2 * ITEM_COUNT;
    kinds();
    mods_items();
    printf("%d of %d checks failed\n", failed, checked);
    return failed != 0;
}
