/* PC-only: see coop_pack.h. */
#include "coop_pack.h"

#include <string.h>

#include "core/game.h"
#include "map/map.h"
#include "player/player.h"

#define PACK_MAGIC 0x32504648
#define GOLD_MOST 999999
#define COUNT_MOST 99
#define STOCK_ENDLESS 255 /* a shop's count of what never runs out */
#define ONE_OF_A_KIND 2   /* ItemCommonDef.flags */
#define KIND_KEY 3        /* ItemCommonDef.type: on the menu's page of keys */

extern PlayerState player_state;
extern u8 item_counts[];
extern GameDefinition item_name_defs[ITEM_COUNT];
extern ItemCommonDef item_common_defs[ITEM_WEAPON_FIRST];
extern u8 trade_stock_1[ITEM_COUNT], trade_stock_2[ITEM_COUNT], trade_stock_3[ITEM_COUNT], trade_stock_4[ITEM_COUNT],
    trade_stock_5[ITEM_COUNT];
int Player_CannotCarryItem(int item);
void Player_AddItem(int item);
void Menu_AddKeyItem(s32 key);

static u8 *const own_stock[COOP_SHOPS] = {trade_stock_1, trade_stock_2, trade_stock_3, trade_stock_4, trade_stock_5};

static struct {
    u8 had[ITEM_COUNT];
    u8 host_has[ITEM_COUNT];               /* shared, the host's to say */
    u8 stock[COOP_SHOPS][ITEM_COUNT];      /* shared: as the scripts left it */
    u8 stock_told[COOP_SHOPS][ITEM_COUNT]; /* that, as last looked at */
    u8 own_seen[COOP_SHOPS][ITEM_COUNT];   /* the game's own, as last looked at */
} room;

/* Runs of item numbers. Most have a flag in the game's table (ItemCommonDef.flags, bits 0 to 2: a key, one of a kind, the
   story's); the Icons of Healing and Ice, the Rock of Life, the Forest Dew and the Strange Egg have none and are here by hand */
static const struct {
    s16 first, count;
} partys[] = {{1, 5}, {ITEM_KEY_FIRST, ITEM_KEY_LAST - ITEM_KEY_FIRST + 1}, {100, 8}, {114, 1}, {120, 1}, {125, 1}, {130, 1}, {134, 10}, {149, 1}};
#define PARTYS_RUNS (int)(sizeof(partys) / sizeof(partys[0]))
_Static_assert(sizeof(partys) / sizeof(partys[0]) + 2 == COOP_PACK_REGIONS, "the runs, the host's pack and the stock");

int CoopPack_Partys(int item) {
    int i;

    for (i = 0; i < PARTYS_RUNS; i++) {
        if (item >= partys[i].first && item < partys[i].first + partys[i].count) {
            return 1;
        }
    }
    return 0;
}

static int exists(int item) {
    return item > 0 && item < ITEM_COUNT && *(const u16 *)&item_name_defs[item] != 0;
}

static int one_of_a_kind(int item) {
    return item >= ITEM_WEAPON_FIRST || (item_common_defs[item].flags & ONE_OF_A_KIND) != 0;
}

/* ---- The shops ---- */

/* A count after the change from `before` to `after` was made to another copy of it. None and endless are so for everyone. */
static u8 changed_too(u8 count, u8 before, u8 after) {
    int sum = count + after - before;

    if (before == after) {
        return count;
    }
    if (after == 0 || after == STOCK_ENDLESS) {
        return after;
    }
    if (count == STOCK_ENDLESS || before == STOCK_ENDLESS) {
        return after;
    }
    return (u8)(sum < 0 ? 0 : sum > COUNT_MOST ? COUNT_MOST : sum);
}

static void tell_stock(void) {
    int shop, i;

    for (shop = 0; shop < COOP_SHOPS; shop++) {
        for (i = 0; i < ITEM_COUNT; i++) {
            if (own_stock[shop][i] != room.own_seen[shop][i]) {
                room.stock[shop][i] = room.stock_told[shop][i] =
                    changed_too(room.stock[shop][i], room.own_seen[shop][i], own_stock[shop][i]);
            }
        }
        memcpy(room.own_seen[shop], own_stock[shop], ITEM_COUNT);
    }
}

static void hear_stock(void) {
    int shop, i;

    for (shop = 0; shop < COOP_SHOPS; shop++) {
        for (i = 0; i < ITEM_COUNT; i++) {
            own_stock[shop][i] = changed_too(own_stock[shop][i], room.stock_told[shop][i], room.stock[shop][i]);
        }
        memcpy(room.own_seen[shop], own_stock[shop], ITEM_COUNT);
    }
    memcpy(room.stock_told, room.stock, sizeof(room.stock));
}

void CoopPack_TradeStarts(void) {
    tell_stock();
}

void CoopPack_TradeEnds(void) {
    int shop;

    for (shop = 0; shop < COOP_SHOPS; shop++) {
        memcpy(room.own_seen[shop], own_stock[shop], ITEM_COUNT);
    }
}

/* ---- The pack ---- */

void CoopPack_Begin(void) {
    int shop, i;

    for (shop = 0; shop < COOP_SHOPS; shop++) {
        memcpy(room.own_seen[shop], own_stock[shop], ITEM_COUNT);
        memcpy(room.stock[shop], own_stock[shop], ITEM_COUNT);
        memcpy(room.stock_told[shop], own_stock[shop], ITEM_COUNT);
    }
    for (i = 0; i < ITEM_COUNT; i++) {
        room.had[i] = room.host_has[i] = item_counts[i] != 0;
    }
}

int CoopPack_Regions(PortCoopRegion regions[COOP_PACK_REGIONS]) {
    int i;

    for (i = 0; i < PARTYS_RUNS; i++) {
        regions[i] = (PortCoopRegion){&item_counts[partys[i].first], (size_t)partys[i].count, PORT_COOP_COUNTS};
    }
    regions[i++] = (PortCoopRegion){room.host_has, sizeof(room.host_has), PORT_COOP_STATE};
    regions[i++] = (PortCoopRegion){room.stock, sizeof(room.stock), PORT_COOP_STATE};
    return i;
}

/* What the host bought between two rooms is missing from its stock: only what came to the shops counts */
static void catch_up_stock(void) {
    int shop, i;

    for (shop = 0; shop < COOP_SHOPS; shop++) {
        for (i = 0; i < ITEM_COUNT; i++) {
            if (room.stock[shop][i] > room.stock_told[shop][i]) {
                own_stock[shop][i] = changed_too(own_stock[shop][i], room.stock_told[shop][i], room.stock[shop][i]);
            }
        }
        memcpy(room.own_seen[shop], own_stock[shop], ITEM_COUNT);
    }
    memcpy(room.stock_told, room.stock, sizeof(room.stock));
}

void CoopPack_CatchUp(void) {
    int i;

    catch_up_stock();
    for (i = 1; i < ITEM_COUNT; i++) {
        if (CoopPack_Partys(i)) {
            if (item_counts[i] != 0 && item_common_defs[i].type == KIND_KEY) {
                Menu_AddKeyItem(i);
            }
        } else if (room.host_has[i] && !room.had[i] && exists(i) && one_of_a_kind(i)) {
            CoopPack_TakeItem(i);
        }
    }
}

void CoopPack_Tell(int hosting) {
    int i;

    for (i = 0; i < ITEM_COUNT; i++) {
        room.had[i] |= item_counts[i] != 0;
        if (hosting) {
            room.host_has[i] = item_counts[i] != 0;
        }
    }
    tell_stock();
}

void CoopPack_Hear(void) {
    hear_stock();
}

int CoopPack_TakeItem(int item) {
    if (!exists(item)) {
        return 0;
    }
    if (CoopPack_Partys(item)) { /* (its count comes with the world) */
        if (item_common_defs[item].type == KIND_KEY) {
            Menu_AddKeyItem(item);
        }
        return 1;
    }
    if (!Player_CannotCarryItem(item)) {
        Player_AddItem(item);
    }
    room.had[item] = 1;
    return 1;
}

int CoopPack_TakeGold(int amount) {
    if (amount <= 0 || amount > GOLD_MOST) {
        return 0;
    }
    player_state.gold = player_state.gold > GOLD_MOST - amount ? GOLD_MOST : player_state.gold + amount;
    return 1;
}

/* ---- A guest's, kept ---- */

void CoopPack_Read(CoopPack *pack) {
    int shop, i;

    pack->magic = PACK_MAGIC;
    pack->gold = player_state.gold;
    memcpy(pack->items, item_counts, sizeof(pack->items));
    for (i = 0; i < ITEM_COUNT; i++) {
        pack->had[i] = room.had[i] || item_counts[i] != 0;
    }
    for (shop = 0; shop < COOP_SHOPS; shop++) {
        memcpy(pack->stock[shop], own_stock[shop], ITEM_COUNT);
    }
    memcpy(pack->stock_told, room.stock_told, sizeof(pack->stock_told));
}

int CoopPack_Valid(const CoopPack *pack) {
    int i;

    if (pack->magic != PACK_MAGIC || pack->gold < 0 || pack->gold > GOLD_MOST) {
        return 0;
    }
    for (i = 0; i < ITEM_COUNT; i++) {
        if (pack->items[i] > COUNT_MOST || pack->had[i] > 1) {
            return 0;
        }
    }
    return 1;
}

/* After CoopPack_Begin */
void CoopPack_Put(const CoopPack *pack) {
    int shop;

    player_state.gold = pack->gold;
    memcpy(item_counts, pack->items, sizeof(pack->items));
    memcpy(room.had, pack->had, sizeof(room.had));
    for (shop = 0; shop < COOP_SHOPS; shop++) {
        memcpy(own_stock[shop], pack->stock[shop], ITEM_COUNT);
        memcpy(room.own_seen[shop], pack->stock[shop], ITEM_COUNT);
    }
    memcpy(room.stock_told, pack->stock_told, sizeof(room.stock_told));
}
