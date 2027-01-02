/* coop_growth_test: what a co-op room's party has grown to (game/coop_growth.h). The game's tables are here once; each part is
   one machine's, and the room's sums are written as the host's word would be. */
#include "coop_growth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "player/player.h"
#include "port/hands.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))

PlayerState player_state;
PlayerLevelStep player_level_steps[100];
u8 spell_levels[6][5];
u16 spell_experience[6][5];
LevelRecord weapon_level_records[70];
HandsState port_hands_state;

static int levels_told, picked;
void Player_PickChargingMagic(void) { picked++; }
/* (the game's own, without the notices) */
void Player_AddExperience(int amount) {
    int level;

    player_state.experience += amount;
    for (level = player_state.level + 1; level < 100; level++) {
        if (player_state.experience >= player_level_steps[level].experience) {
            player_state.level++;
            player_state.hp_base += player_level_steps[level].hp_gain;
            player_state.mp_base += player_level_steps[level].mp_gain;
            player_state.power_base += player_level_steps[level].power_gain;
            player_state.magic_base += player_level_steps[level].magic_gain;
            levels_told++;
        }
    }
}

enum { SUM_HP, SUM_MP, SUM_POWER, SUM_MAGIC, SUM_WEAPON_USES, SUM_MAGIC_USES, SUM_HAND_USES, SUM_SPELLS };
static u32 *sums;

static void new_game(void) {
    memset(&player_state, 0, sizeof(player_state));
    memset(spell_levels, 0, sizeof(spell_levels));
    memset(spell_experience, 0, sizeof(spell_experience));
    memset(weapon_level_records, 0, sizeof(weapon_level_records));
    memset(&port_hands_state, 0, sizeof(port_hands_state));
    player_state.level = 1;
    player_state.hp_base = 50;
    player_state.mp_base = 30;
    player_state.power_base = player_state.magic_base = 10;
    levels_told = picked = 0;
}

static void enter(void) {
    PortCoopRegion regions[COOP_GROWTH_REGIONS];

    CoopGrowth_Begin();
    CoopGrowth_Regions(regions);
    CHECK(regions[0].bytes == &player_state.experience && regions[2].bytes == spell_levels && regions[2].size == 30);
    CHECK(regions[1].kind == PORT_COOP_TOTALS && regions[1].size == (SUM_SPELLS + 30) * 4);
    sums = regions[1].bytes;
}

/* A guest comes to a party of level 3, trained, with a spell */
static void arrives(void) {
    u32 hosts[SUM_SPELLS + 30];

    new_game();
    Player_AddExperience(250);
    player_state.power_base += 7; /* (five of a fruit and two trained) */
    player_state.hp_base += 3;
    player_state.weapon_use_count = 42;
    weapon_level_records[0].use_count = 200;
    weapon_level_records[0].level_index = 1;
    spell_levels[1][2] = 2;
    spell_experience[1][2] = 60;
    enter();
    memcpy(hosts, sums, sizeof(hosts));

    new_game();
    enter();
    memcpy(sums, hosts, sizeof(hosts));
    player_state.experience = 250;
    spell_levels[1][2] = 2;
    CoopGrowth_Arrive();
    CHECK(player_state.level == 3 && levels_told == 0);
    CHECK(player_state.hp_base == 50 + 2 * 12 + 3 && player_state.mp_base == 30 + 2 * 6 && player_state.power_base == 10 + 2 * 3 + 7 &&
          player_state.magic_base == 10 + 2 * 2);
    CHECK(player_state.weapon_use_count == 42 && weapon_level_records[0].use_count == 200 && weapon_level_records[0].level_index == 1);
    CHECK(spell_experience[1][2] == 60);
    CoopGrowth_Tell();
    CHECK(memcmp(sums, hosts, sizeof(hosts)) == 0); /* (nothing of it is a gain of its own) */
}

static void grows(void) {
    u32 power;

    new_game();
    enter();
    power = sums[SUM_POWER];
    /* a level here is not told as strength: each machine has it from the experience */
    Player_AddExperience(100);
    CoopGrowth_Tell();
    CHECK(player_state.level == 2 && sums[SUM_POWER] == power && player_state.power_base == 13);
    /* a fruit here, one there, and a level there */
    player_state.power_base += 1;
    CoopGrowth_Tell();
    CHECK(sums[SUM_POWER] == power + 1);
    sums[SUM_POWER] += 5;
    player_state.experience += 100;
    levels_told = 0;
    CoopGrowth_Hear();
    CHECK(player_state.level == 3 && levels_told == 1 && player_state.power_base == 10 + 2 * 3 + 6);
    CoopGrowth_Tell();
    CHECK(sums[SUM_POWER] == power + 6);
    /* the count to the next point goes round, here and there */
    player_state.weapon_use_count = 98;
    CoopGrowth_Tell();
    player_state.weapon_use_count = 1;
    CoopGrowth_Tell();
    CHECK(sums[SUM_WEAPON_USES] == 101);
    sums[SUM_WEAPON_USES] += 50;
    CoopGrowth_Hear();
    CHECK(player_state.weapon_use_count == 51);
}

/* Blows with the bare hands by two at once: the level comes though no one's was the very 180th */
static void bare_hands(void) {
    new_game();
    enter();
    weapon_level_records[0].use_count = 179;
    CoopGrowth_Tell();
    sums[SUM_HAND_USES] += 2;
    CoopGrowth_Hear();
    CHECK(weapon_level_records[0].use_count == 181 && weapon_level_records[0].level_index == 1);
    sums[SUM_HAND_USES] = 485;
    CoopGrowth_Hear();
    CHECK(weapon_level_records[0].use_count == 480 && weapon_level_records[0].level_index == 2);
    CoopGrowth_Tell();
    CHECK(sums[SUM_HAND_USES] == 485);
}

/* Another raises and learns spells: this one's are the same, in hand and waiting */
static void spells(void) {
    new_game();
    spell_levels[0][1] = 1; /* numbers 4 to 6 */
    player_state.equipped_magic = 4;
    player_state.shortcut_type = HOTKEY_SPELL;
    player_state.shortcut = 4;
    port_hands_state.hands[HAND_SPELL].slots[1] = 4;
    port_hands_state.hands[HAND_HOTKEY].slots[2] = HOTKEY_VALUE(HOTKEY_SPELL, 4);
    port_hands_state.hands[HAND_HOTKEY].slots[3] = HOTKEY_VALUE(HOTKEY_ITEM, 4);
    enter();
    CHECK(CoopGrowth_SpellNow(4) == 4 && CoopGrowth_SpellNow(6) == 4 && CoopGrowth_SpellNow(7) == 0 && CoopGrowth_SpellNow(0) == 0 &&
          CoopGrowth_SpellNow(91) == 0);
    CoopGrowth_Tell();
    CoopGrowth_Hear();
    CHECK(picked == 0);
    spell_levels[0][1] = 2;
    sums[SUM_SPELLS + 1] = 400; /* (past the game's most) */
    CoopGrowth_Hear();
    CHECK(player_state.equipped_magic == 5 && player_state.shortcut == 5 && picked == 1 && spell_experience[0][1] == 150);
    CHECK(port_hands_state.hands[HAND_SPELL].slots[1] == 5 && port_hands_state.hands[HAND_HOTKEY].slots[2] == HOTKEY_VALUE(HOTKEY_SPELL, 5) &&
          port_hands_state.hands[HAND_HOTKEY].slots[3] == HOTKEY_VALUE(HOTKEY_ITEM, 4));
}

/* Whatever a hostile host says the sums are */
static void wild(void) {
    int i;

    new_game();
    enter();
    for (i = 0; i < SUM_SPELLS + 30; i++) {
        sums[i] = i % 2 ? 999999 : 0;
    }
    player_state.experience = 999999;
    CoopGrowth_Arrive();
    CHECK(player_state.level == 99 && player_state.hp_base >= 1 && player_state.mp_base <= 9999 && player_state.power_base >= 0);
    CHECK(player_state.weapon_use_count < 100 && player_state.magic_use_count < 100 && weapon_level_records[0].level_index <= 2);
}

int main(void) {
    int i;

    for (i = 2; i < 100; i++) {
        player_level_steps[i] = (PlayerLevelStep){(i - 1) * 100, 12, 6, 3, 2};
    }
    arrives();
    grows();
    bare_hands();
    spells();
    wild();
    printf("coop_growth_test: ok\n");
    return 0;
}
