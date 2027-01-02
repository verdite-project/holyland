/* PC-only: see coop_growth.h. */
#include "coop_growth.h"

#include <string.h>

#include "common.h"
#include "player/player.h"
#include "port/hands.h"

#define LEVELS 100
#define SPELL_ROWS 6
#define ROW_SPELLS 5
#define SPELLS (SPELL_ROWS * ROW_SPELLS)
#define SPELL_USES_MOST 150 /* (Player_CountMagicUse; level 2 at 50, 3 here) */
#define HAND_USES_2 180     /* (Player_CountWeaponUse) */
#define HAND_USES_3 480
#define USES_A_POINT 100    /* every so many uses strength or magic goes up by one, and the count starts again */
#define BASE_MOST 9999
#define NOTHING_TRAINED 10000 /* a trained sum says this much more than it is: it may be less than none, and a shared one may not */

extern PlayerState player_state;
extern const PlayerLevelStep player_level_steps[];
extern u8 spell_levels[SPELL_ROWS][ROW_SPELLS];
extern u16 spell_experience[SPELL_ROWS][ROW_SPELLS];
extern LevelRecord weapon_level_records[];
void Player_AddExperience(int amount);
void Player_PickChargingMagic(void);

enum { HP, MP, POWER, MAGIC, STATS };

/* Sums, as the room shares them */
typedef struct {
    u32 trained[STATS]; /* beyond what the level gives */
    u32 weapon_uses, magic_uses, hand_uses;
    u32 spell_uses[SPELLS];
} Sums;
static Sums sums; /* shared */
static Sums seen; /* this player's own as last looked at: what it has more of now is a gain to tell */
static u8 levels_seen[SPELL_ROWS][ROW_SPELLS];

/* What the levels up to this one gave */
static s32 given_by(int level, int stat) {
    s32 sum = 0;
    int i;

    for (i = 2; i <= level && i < LEVELS; i++) {
        const PlayerLevelStep *step = &player_level_steps[i];

        sum += stat == HP ? step->hp_gain : stat == MP ? step->mp_gain : stat == POWER ? step->power_gain : step->magic_gain;
    }
    return sum;
}

static s32 *base_of(int stat) {
    switch (stat) {
    case HP: return &player_state.hp_base;
    case MP: return &player_state.mp_base;
    case POWER: return &player_state.power_base;
    default: return &player_state.magic_base;
    }
}

static void read_own(Sums *own) {
    int i;

    for (i = 0; i < STATS; i++) {
        own->trained[i] = (u32)(*base_of(i) - given_by(player_state.level, i) + NOTHING_TRAINED);
    }
    own->weapon_uses = (u32)player_state.weapon_use_count;
    own->magic_uses = (u32)player_state.magic_use_count;
    own->hand_uses = (u16)weapon_level_records[0].use_count;
    for (i = 0; i < SPELLS; i++) {
        own->spell_uses[i] = spell_experience[i / ROW_SPELLS][i % ROW_SPELLS];
    }
}

static u32 least(u32 a, u32 b) {
    return a < b ? a : b;
}

static void put_own(void) {
    LevelRecord *hands = &weapon_level_records[0];
    int i;

    for (i = 0; i < STATS; i++) {
        s32 base = (s32)sums.trained[i] - NOTHING_TRAINED + given_by(player_state.level, i), fewest = i == HP ? 1 : 0;

        *base_of(i) = base < fewest ? fewest : base > BASE_MOST ? BASE_MOST : base;
    }
    player_state.weapon_use_count = (s32)(sums.weapon_uses % USES_A_POINT);
    player_state.magic_use_count = (s32)(sums.magic_uses % USES_A_POINT);
    hands->use_count = (s16)least(sums.hand_uses, HAND_USES_3);
    if (sums.hand_uses >= HAND_USES_3) { /* (the game looks for the very use, which two players' blows may step over) */
        hands->level_index = 2;
    } else if (sums.hand_uses >= HAND_USES_2 && hands->level_index < 1) {
        hands->level_index = 1;
    }
    for (i = 0; i < SPELLS; i++) {
        spell_experience[i / ROW_SPELLS][i % ROW_SPELLS] = (u16)least(sums.spell_uses[i], SPELL_USES_MOST);
    }
    read_own(&seen);
    memcpy(levels_seen, spell_levels, sizeof(levels_seen));
}

void CoopGrowth_Begin(void) {
    read_own(&seen);
    sums = seen;
    memcpy(levels_seen, spell_levels, sizeof(levels_seen));
}

void CoopGrowth_Regions(PortCoopRegion regions[COOP_GROWTH_REGIONS]) {
    regions[0] = (PortCoopRegion){&player_state.experience, sizeof(player_state.experience), PORT_COOP_TOTALS};
    regions[1] = (PortCoopRegion){&sums, sizeof(sums), PORT_COOP_TOTALS};
    regions[2] = (PortCoopRegion){spell_levels, sizeof(spell_levels), PORT_COOP_SPELL_LEVELS};
}

void CoopGrowth_Tell(void) {
    Sums own;
    int i;

    read_own(&own);
    for (i = 0; i < STATS; i++) {
        sums.trained[i] += own.trained[i] - seen.trained[i];
    }
    sums.weapon_uses += (own.weapon_uses + USES_A_POINT - seen.weapon_uses) % USES_A_POINT;
    sums.magic_uses += (own.magic_uses + USES_A_POINT - seen.magic_uses) % USES_A_POINT;
    sums.hand_uses += own.hand_uses - seen.hand_uses;
    for (i = 0; i < SPELLS; i++) {
        sums.spell_uses[i] += own.spell_uses[i] - seen.spell_uses[i];
    }
    seen = own;
    memcpy(levels_seen, spell_levels, sizeof(levels_seen));
}

int CoopGrowth_SpellNow(int spell) {
    int place = (spell - 1) / 3, level;

    if (spell < 1 || place >= SPELLS) {
        return 0;
    }
    level = spell_levels[place / ROW_SPELLS][place % ROW_SPELLS];
    return level != 0 ? place * 3 + level : 0;
}

/* A spell whose level another player raised is another number, in the hand and wherever it waits for one
   (Player_CountMagicUse does this for the one it counts) */
static void follow_spells(void) {
    Hand *spells = &port_hands_state.hands[HAND_SPELL], *hotkeys = &port_hands_state.hands[HAND_HOTKEY];
    int i;

    if (memcmp(levels_seen, spell_levels, sizeof(levels_seen)) == 0) {
        return;
    }
    player_state.equipped_magic = (u8)CoopGrowth_SpellNow(player_state.equipped_magic);
    if (player_state.shortcut_type == HOTKEY_SPELL) {
        player_state.shortcut = CoopGrowth_SpellNow(player_state.shortcut);
    }
    for (i = 0; i < HAND_SLOTS_MAX; i++) {
        spells->slots[i] = CoopGrowth_SpellNow(spells->slots[i]);
        if (HOTKEY_TYPE(hotkeys->slots[i]) == HOTKEY_SPELL) {
            int now = CoopGrowth_SpellNow(HOTKEY_NUMBER(hotkeys->slots[i]));

            hotkeys->slots[i] = now != 0 ? HOTKEY_VALUE(HOTKEY_SPELL, now) : 0;
        }
    }
    Player_PickChargingMagic();
}

void CoopGrowth_Hear(void) {
    Player_AddExperience(0); /* (the sum is there already: only the levels it now reaches) */
    follow_spells();
    put_own();
}

void CoopGrowth_Arrive(void) {
    player_state.level = 1;
    while (player_state.level + 1 < LEVELS && player_state.experience >= player_level_steps[player_state.level + 1].experience) {
        player_state.level++;
    }
    weapon_level_records[0].level_index = 0;
    put_own();
}
