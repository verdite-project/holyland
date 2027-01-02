/* coop_pack_test: each player's own pack and shops in a co-op room (game/coop_pack.h). The game's tables are here once; each
   part is one machine's, and the room's copies are written as another's changes would be. */
#include "coop_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/game.h"
#include "map/map.h"
#include "player/player.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))
#define HERB 6
#define KEY 47
#define SWORD (ITEM_WEAPON_FIRST + 3)
#define SHIELD (ITEM_WEAPON_FIRST + 75)
#define NO_SUCH (ITEM_WEAPON_FIRST + 69)

PlayerState player_state;
GameDefinition item_name_defs[ITEM_COUNT];
ItemCommonDef item_common_defs[ITEM_WEAPON_FIRST];
u8 item_counts[ITEM_COUNT];
u8 trade_stock_1[ITEM_COUNT], trade_stock_2[ITEM_COUNT], trade_stock_3[ITEM_COUNT], trade_stock_4[ITEM_COUNT], trade_stock_5[ITEM_COUNT];

static int keys_listed;
void Menu_AddKeyItem(s32 key) { keys_listed += key == KEY; }
int Player_CannotCarryItem(int item) { return item_counts[item] >= (item >= ITEM_WEAPON_FIRST ? 1 : 99); }
void Player_AddItem(int item) { item_counts[item]++; }

static u8 *host_has, *stock; /* the room's copies */
static u8 *shared(int shop, int item) { return &stock[shop * ITEM_COUNT + item]; }

static void enter(const CoopPack *pack) {
    PortCoopRegion regions[COOP_PACK_REGIONS];
    int count, i;

    CoopPack_Begin();
    if (pack != NULL) {
        CoopPack_Put(pack);
    }
    count = CoopPack_Regions(regions);
    CHECK(count == COOP_PACK_REGIONS);
    for (i = 0; i < count - 2; i++) { /* (of the pack itself only the party's) */
        size_t k;

        for (k = 0; k < regions[i].size; k++) {
            CHECK(regions[i].kind == PORT_COOP_COUNTS && CoopPack_Partys((int)((u8 *)regions[i].bytes - item_counts + k)));
        }
    }
    host_has = regions[count - 2].bytes;
    stock = regions[count - 1].bytes;
    CHECK(regions[count - 1].size == COOP_SHOPS * ITEM_COUNT);
}

static void new_game(void) {
    memset(item_counts, 0, sizeof(item_counts));
    memset(trade_stock_1, 0, sizeof(trade_stock_1));
    memset(trade_stock_2, 0, sizeof(trade_stock_2));
    item_counts[HERB] = 2;
    player_state.gold = 50;
    trade_stock_1[HERB] = 255;
    trade_stock_2[SWORD] = 1;
    trade_stock_2[HERB] = 5;
}

static void shops(void) {
    new_game();
    enter(NULL);
    /* bought here: no one else's stock is less */
    CoopPack_TradeStarts();
    trade_stock_2[SWORD] = 0;
    trade_stock_2[HERB] = 3;
    CoopPack_TradeEnds();
    CoopPack_Tell(1);
    CHECK(*shared(1, SWORD) == 1 && *shared(1, HERB) == 5);
    /* a script here restocks: everyone's, by as much */
    trade_stock_2[HERB] += 4;
    trade_stock_1[HERB] = 0;
    CoopPack_Tell(1);
    CHECK(*shared(1, HERB) == 9 && *shared(0, HERB) == 0);
    CoopPack_Hear();
    CHECK(trade_stock_2[HERB] == 7 && trade_stock_2[SWORD] == 0);
    /* a script on another's machine */
    *shared(1, HERB) = 11;
    *shared(1, SHIELD) = 1;
    *shared(0, HERB) = 255;
    CoopPack_Hear();
    CHECK(trade_stock_2[HERB] == 9 && trade_stock_2[SHIELD] == 1 && trade_stock_1[HERB] == 255 && trade_stock_2[SWORD] == 0);
    CoopPack_Tell(1);
    CHECK(*shared(1, HERB) == 11);
    /* one just before the shop opens is told all the same */
    trade_stock_2[HERB] += 2;
    CoopPack_TradeStarts();
    trade_stock_2[HERB] -= 2;
    CoopPack_TradeEnds();
    CHECK(*shared(1, HERB) == 13);
}

static void finds(void) {
    new_game();
    enter(NULL);
    CHECK(CoopPack_TakeItem(HERB) && item_counts[HERB] == 3);
    CHECK(CoopPack_TakeItem(SWORD) && CoopPack_TakeItem(SWORD) && item_counts[SWORD] == 1);
    item_counts[HERB] = 99;
    CHECK(CoopPack_TakeItem(HERB) && item_counts[HERB] == 99);
    CHECK(!CoopPack_TakeItem(NO_SUCH) && !CoopPack_TakeItem(0) && !CoopPack_TakeItem(-1) && !CoopPack_TakeItem(ITEM_COUNT));
    keys_listed = 0;
    CHECK(CoopPack_TakeItem(KEY) && item_counts[KEY] == 0 && keys_listed == 1); /* (the count is the world's) */
    CHECK(CoopPack_TakeGold(30) && player_state.gold == 80);
    CHECK(!CoopPack_TakeGold(0) && !CoopPack_TakeGold(-5) && !CoopPack_TakeGold(1000000) && player_state.gold == 80);
    CHECK(CoopPack_TakeGold(999999) && player_state.gold == 999999);
}

/* A guest comes to a game well under way, sells what it was given, leaves, and comes back */
static void late(void) {
    static CoopPack pack, wrong;

    new_game();
    enter(NULL);
    host_has[SWORD] = host_has[HERB] = host_has[NO_SUCH] = 1;
    item_counts[KEY] = 1;
    *shared(1, SWORD) = 0; /* (the host bought it before the room was opened) */
    *shared(1, SHIELD) = 1;
    keys_listed = 0;
    CoopPack_CatchUp();
    CHECK(item_counts[SWORD] == 1 && item_counts[HERB] == 2 && item_counts[NO_SUCH] == 0 && keys_listed == 1);
    CHECK(trade_stock_2[SWORD] == 1 && trade_stock_2[SHIELD] == 1);
    CoopPack_Tell(0);
    CHECK(host_has[SWORD] == 1 && *shared(1, SWORD) == 0);
    item_counts[SWORD] = 0;
    trade_stock_2[SHIELD] = 0;
    player_state.gold = 700;
    CoopPack_Read(&pack);
    CHECK(CoopPack_Valid(&pack));

    new_game();
    enter(&pack);
    CHECK(player_state.gold == 700 && item_counts[SWORD] == 0 && trade_stock_2[SHIELD] == 0);
    host_has[SWORD] = host_has[SHIELD] = 1; /* (the shield was found while it was away) */
    *shared(1, SHIELD) = 1;
    *shared(1, HERB) = 8;
    CoopPack_CatchUp();
    CHECK(item_counts[SWORD] == 0 && item_counts[SHIELD] == 1 && trade_stock_2[SHIELD] == 0 && trade_stock_2[HERB] == 8);

    wrong = pack, wrong.gold = -1;
    CHECK(!CoopPack_Valid(&wrong));
    wrong = pack, wrong.gold = 1000000;
    CHECK(!CoopPack_Valid(&wrong));
    wrong = pack, wrong.items[HERB] = 100;
    CHECK(!CoopPack_Valid(&wrong));
    wrong = pack, wrong.had[HERB] = 2;
    CHECK(!CoopPack_Valid(&wrong));
    memset(&wrong, 0, sizeof(wrong));
    CHECK(!CoopPack_Valid(&wrong));
}

int main(void) {
    int i;

    for (i = 1; i < ITEM_COUNT; i++) {
        *(u16 *)&item_name_defs[i] = i != NO_SUCH;
    }
    item_common_defs[KEY].type = 3;
    CHECK(CoopPack_Partys(KEY) && CoopPack_Partys(1) && CoopPack_Partys(149) && !CoopPack_Partys(HERB) && !CoopPack_Partys(0));
    CHECK(!CoopPack_Partys(145) && !CoopPack_Partys(ITEM_WEAPON_FIRST));
    shops();
    finds();
    late();
    printf("coop_pack_test: ok\n");
    return 0;
}
