/* PC-only: see coop_pack.h. */
#include "coop_pack.h"

#include <string.h>

#include "core/game.h"
#include "item/item.h"
#include "map/map.h"
#include "player/player.h"

#define WEAPONS (ITEM_WORN_FIRST - ITEM_WEAPON_FIRST)
#define WORN_ITEMS (ITEM_COUNT - ITEM_WORN_FIRST)
#define ONE_OF_A_KIND 2 /* ItemCommonDef.flags */
#define KIND_KEY 3      /* ItemCommonDef.type: on the menu's page of keys */

extern PlayerState player_state;
extern u8 item_counts[ITEM_COUNT];
extern GameDefinition item_name_defs[ITEM_COUNT];
extern ItemCommonDef item_common_defs[ITEM_WEAPON_FIRST];
extern u8 trade_stock_1[ITEM_COUNT], trade_stock_2[ITEM_COUNT], trade_stock_3[ITEM_COUNT], trade_stock_4[ITEM_COUNT],
    trade_stock_5[ITEM_COUNT];
extern LevelRecord weapon_level_records[WEAPONS];
extern LevelRecord worn_item_level_records[WORN_ITEMS];
extern ClockTime current_play_time;
void PlayTime_Update(void);
void PlayTime_Resume(ClockTime play_time);
void Menu_AddKeyItem(s32 key);

static ClockTime hosts_play_time; /* shared, the host's to say */
static u8 told[ITEM_COUNT];       /* the pack when this machine's changes went out */
static u8 before_trade[ITEM_COUNT];

void CoopPack_Regions(PortCoopRegion regions[COOP_PACK_REGIONS]) {
    const PortCoopRegion all[COOP_PACK_REGIONS] = {
        {item_counts, ITEM_COUNT, PORT_COOP_COUNTS},
        {&player_state.gold, sizeof(player_state.gold), PORT_COOP_TOTALS},
        /* (255 in a shop's stock: as many as wanted) */
        {trade_stock_1, ITEM_COUNT, PORT_COOP_STATE},
        {trade_stock_2, ITEM_COUNT, PORT_COOP_STATE},
        {trade_stock_3, ITEM_COUNT, PORT_COOP_STATE},
        {trade_stock_4, ITEM_COUNT, PORT_COOP_STATE},
        {trade_stock_5, ITEM_COUNT, PORT_COOP_STATE},
        /* (the bare hands, which all use at once, are not a thing of the pack: coop_growth.h) */
        {&weapon_level_records[1], (WEAPONS - 1) * sizeof(LevelRecord), PORT_COOP_GEAR},
        {worn_item_level_records, WORN_ITEMS * sizeof(LevelRecord), PORT_COOP_GEAR},
        {&hosts_play_time, sizeof(hosts_play_time), PORT_COOP_STATE},
    };

    memcpy(regions, all, sizeof(all));
}

void CoopPack_Note(void) {
    memcpy(told, item_counts, sizeof(told));
}

static int exists(int item) {
    return item > 0 && *(const u16 *)&item_name_defs[item] != 0;
}

static int one_of_a_kind(int item) {
    return item >= ITEM_WEAPON_FIRST || (item_common_defs[item].flags & ONE_OF_A_KIND) != 0;
}

static void list_new_keys(void) {
    int i;

    for (i = 1; i < ITEM_WEAPON_FIRST; i++) {
        if (item_counts[i] != 0 && told[i] == 0 && item_common_defs[i].type == KIND_KEY) {
            Menu_AddKeyItem(i);
        }
    }
}

void CoopPack_Arrive(void) {
    ClockTime now = hosts_play_time;

    now.sec %= 60;
    now.min %= 60;
    now.hour %= 99;
    PlayTime_Resume(now);
    PlayTime_Update();
    memset(told, 0, sizeof(told));
    list_new_keys();
    CoopPack_Note();
}

void CoopPack_HostTells(void) {
    int i;

    for (i = 0; i < ITEM_COUNT; i++) {
        if (item_counts[i] != 0 && !exists(i) && told[i] == 0) { /* (told already: the save's own, left as it is) */
            item_counts[i] = 0;
        } else if (item_counts[i] > 1 && one_of_a_kind(i)) {
            item_counts[i] = 1;
        }
    }
    PlayTime_Update();
    hosts_play_time = current_play_time;
    CoopPack_Note();
}

void CoopPack_Hear(void) {
    list_new_keys();
}

void CoopPack_TradeStarts(void) {
    memcpy(before_trade, item_counts, sizeof(before_trade));
}

int CoopPack_TradeEnds(PortCoopNews *news, int most) {
    int count = 0, i;

    for (i = 1; i < ITEM_COUNT && count < most; i++) {
        int more = item_counts[i] - before_trade[i];

        if (more != 0) {
            news[count++] = (PortCoopNews){.what = more > 0 ? PORT_COOP_BOUGHT : PORT_COOP_SOLD, .item = i, .count = more > 0 ? more : -more};
        }
    }
    return count;
}
