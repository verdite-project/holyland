/* coop_pack_test: the one pack of a co-op room's players (game/coop_pack.h). The game's tables are here once. */
#include "coop_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/game.h"
#include "item/item.h"
#include "map/map.h"
#include "player/player.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))
#define HERB 6
#define KEY 47
#define CRYSTAL 90 /* one of a kind, for this test */
#define SWORD (ITEM_WEAPON_FIRST + 3)
#define NO_SUCH (ITEM_WEAPON_FIRST + 69)

PlayerState player_state;
GameDefinition item_name_defs[ITEM_COUNT];
ItemCommonDef item_common_defs[ITEM_WEAPON_FIRST];
u8 item_counts[ITEM_COUNT];
u8 trade_stock_1[ITEM_COUNT], trade_stock_2[ITEM_COUNT], trade_stock_3[ITEM_COUNT], trade_stock_4[ITEM_COUNT], trade_stock_5[ITEM_COUNT];
LevelRecord weapon_level_records[70], worn_item_level_records[160];
ClockTime current_play_time;

static int keys_listed;
static ClockTime resumed;
void Menu_AddKeyItem(s32 key) { keys_listed += key == KEY; }
void PlayTime_Update(void) {}
void PlayTime_Resume(ClockTime play_time) { resumed = play_time; }

static void regions(void) {
    PortCoopRegion all[COOP_PACK_REGIONS];
    int i;

    CoopPack_Regions(all);
    CHECK(all[0].bytes == item_counts && all[0].size == ITEM_COUNT && all[1].bytes == &player_state.gold);
    for (i = 0; i < COOP_PACK_REGIONS; i++) {
        CHECK(all[i].bytes != NULL && all[i].size != 0);
        if (all[i].kind == PORT_COOP_GEAR) {
            CHECK(all[i].size % sizeof(LevelRecord) == 0);
        }
    }
    CHECK(all[7].bytes == &weapon_level_records[1] && all[7].size == 69 * sizeof(LevelRecord)); /* (the bare hands are not in it) */
}

static void host_tells(void) {
    memset(item_counts, 0, sizeof(item_counts));
    CoopPack_Note();
    item_counts[HERB] = 99;
    item_counts[SWORD] = item_counts[CRYSTAL] = 2; /* (two picked it up at once) */
    item_counts[NO_SUCH] = 1;
    CoopPack_HostTells();
    CHECK(item_counts[HERB] == 99 && item_counts[SWORD] == 1 && item_counts[CRYSTAL] == 1 && item_counts[NO_SUCH] == 0);
}

static void keys(void) {
    memset(item_counts, 0, sizeof(item_counts));
    item_counts[KEY] = 1;
    keys_listed = 0;
    CoopPack_Arrive();
    CHECK(keys_listed == 1 && resumed.sec < 60);
    CoopPack_Note();
    CoopPack_Hear();
    CHECK(keys_listed == 1);
    item_counts[KEY] = 0;
    CoopPack_Note();
    item_counts[KEY] = 1; /* (another's) */
    CoopPack_Hear();
    CHECK(keys_listed == 2);
}

static void trade(void) {
    PortCoopNews news[2];

    memset(item_counts, 0, sizeof(item_counts));
    item_counts[HERB] = 5;
    CoopPack_TradeStarts();
    CHECK(CoopPack_TradeEnds(news, 2) == 0);
    item_counts[HERB] = 2;
    item_counts[SWORD] = 1;
    CHECK(CoopPack_TradeEnds(news, 2) == 2);
    CHECK(news[0].what == PORT_COOP_SOLD && news[0].item == HERB && news[0].count == 3 && news[0].gold == 0);
    CHECK(news[1].what == PORT_COOP_BOUGHT && news[1].item == SWORD && news[1].count == 1);
    item_counts[KEY] = 1;
    CHECK(CoopPack_TradeEnds(news, 2) == 2);
}

int main(void) {
    int i;

    for (i = 1; i < ITEM_COUNT; i++) {
        *(u16 *)&item_name_defs[i] = i != NO_SUCH;
    }
    item_common_defs[KEY].type = 3;
    item_common_defs[CRYSTAL].flags = 2;
    regions();
    host_tells();
    keys();
    trade();
    printf("coop_pack_test: ok\n");
    return 0;
}
