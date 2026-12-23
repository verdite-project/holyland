/* verdot_player.c: PC-only. The player as mods' scripts ask of them (verdot_player.h). */
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "content.h"
#include "core/game.h"
#include "effect/effect.h"
#include "item/item.h"
#include "player/player.h"
#include "port/own_text.h"
#include "mod_magic.h"
#include "verdot_player.h"
#include "verdot_values.h"

#define EQUIPMENT_SLOTS 8
#define SPELL_SCHOOLS 6
#define SPELLS_A_SCHOOL 5
#define SPELL_LEVELS 3      /* rows of param/magic.prm to a spell, one for each level, from row 1 */
#define NAME_BYTES 256

extern PlayerState player_state;
extern u8 item_counts[];
extern u8 spell_levels[SPELL_SCHOOLS][SPELLS_A_SCHOOL];
extern GameDefinition item_name_defs[ITEM_ROOM];
extern FxTableEntry fx_table[];
extern PlayerItemDef weapon_defs[];
void Player_RecomputeStats(void);
void Player_AddExperience(int amount);
int Player_CastMagic(int magic);
#define FULL_GAUGE 5000 /* PlayerState.magic_gauge */
#define MOST_MP 999
void Player_LoadArmModels(void);
void Sound_LoadMgBank(int bank);
void Hands_HoldWeapon(int weapon); /* game/hands.c */
int Hands_HoldSpell(int spell);
extern GameStatus game_status;

/* ---- What the player is: numbers by name ------------------------------------------------------------------------ */
typedef struct {
    const char *name;
    s32 *number;
    int most; /* what a script may put, from 0 (from 1 for `least`) */
    int least;
    int counts_in_stats; /* the numbers in effect are worked out again from it */
} PlayerNumber;

static const PlayerNumber player_numbers[] = {
    {"hp", &player_state.hp_now, 9999, 0, 0},
    {"mp", &player_state.mp_now, 9999, 0, 0},
    {"base_hp", &player_state.hp_base, 9999, 1, 1},
    {"base_mp", &player_state.mp_base, 999, 0, 1},
    {"base_strength", &player_state.power_base, 999, 0, 1},
    {"base_magic", &player_state.magic_base, 999, 0, 1},
    {"strength", &player_state.power, -1, 0, 0}, /* (-1: only read) */
    {"magic", &player_state.magic, -1, 0, 0},
    {"level", &player_state.level, 99, 1, 0},
    {"experience", &player_state.experience, 999999, 0, 0},
    {"gold", &player_state.gold, 999999, 0, 0},
    {"weight", &player_state.weight, -1, 0, 0},
    {"max_weight", &player_state.max_weight, -1, 0, 0},
};

static const PlayerNumber *number_named(const char *name) {
    size_t i;

    for (i = 0; i < sizeof(player_numbers) / sizeof(player_numbers[0]); i++) {
        if (strcmp(player_numbers[i].name, name) == 0) {
            return &player_numbers[i];
        }
    }
    return NULL;
}

static const char *player_get(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const PlayerNumber *number = takes(args, count, "t") ? number_named(args[0].text) : NULL;

    if (number == NULL) {
        return "the player has no such number";
    }
    put_int(result, *number->number);
    return NULL;
}

static const char *player_set(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const PlayerNumber *number = takes(args, count, "ti") ? number_named(args[0].text) : NULL;

    (void)result;
    if (number == NULL || number->most < 0) {
        return "the player has no such number to set";
    }
    *number->number = clamp_int(args[1].number, number->least, number->most);
    if (number->counts_in_stats) {
        Player_RecomputeStats();
    }
    return NULL;
}

/* (how much) as for a kill: levels are gained with it */
static const char *player_gain_experience(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes(args, count, "i")) {
        return "player_gain_experience takes a number";
    }
    Player_AddExperience(clamp_int(args[0].number, 0, 999999));
    return NULL;
}

/* Thousandths of a degree, 0 to -Z and rising to the left as Godot's */
static const char *player_heading(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, (int64_t)(-player_state.rotation.y * 57.29577951f * 1000.0f));
    return count == 0 ? NULL : "player_heading takes nothing";
}

static const char *player_turn(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)result;
    if (!takes(args, count, "i")) {
        return "player_turn takes a heading";
    }
    player_state.rotation.y = -(f32)(args[0].number % 360000) * 0.017453292f / 1000.0f;
    return NULL;
}

/* (slot: EQUIP_ of player/player.h) the item's name there, "" none */
static const char *player_equipped(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    static char number[16];
    const char *name;
    int item;

    if (!takes(args, count, "i") || args[0].number < 0 || args[0].number >= EQUIPMENT_SLOTS) {
        return "player_equipped takes a slot, 0 to 7";
    }
    item = player_state.equipment[args[0].number] + ITEM_WORN_FIRST;
    name = port_content_item_name(item);
    snprintf(number, sizeof(number), "%d", item);
    put_text(result, Item_Kind(item) == ITEM_KIND_NONE || item_counts[item] == 0 ? "" : name != NULL ? name : number);
    return NULL;
}

/* (item) a weapon in hand, or a worn item put on, as the equipment screen does; false: not carried, or neither */
static const char *equip(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int item = takes(args, count, "t") ? named_item(&args[0]) : -1;

    if (item < 0) {
        return "there is no such item";
    }
    put_bool(result, 0);
    if (item_counts[item] == 0 || !Item_IsEquipment(item) ||
        (Item_Kind(item) == ITEM_KIND_SHIELD && weapon_defs[player_state.weapon].action_handler_index != 0)) {
        return NULL; /* (a bow or a weapon for two hands leaves none for a shield) */
    }
    if (Item_IsWeapon(item)) {
        Hands_HoldWeapon(ITEM_WEAPON_INDEX(item));
    } else {
        player_state.equipment[Item_Kind(item) - ITEM_KIND_SHIELD] = ITEM_WORN_INDEX(item);
        Player_RecomputeStats();
        Player_LoadArmModels();
    }
    put_bool(result, 1);
    return NULL;
}

/* (item) as from the menu, at the next frame: scripts are asked and told as they are then */
static const char *use_item(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int item = takes(args, count, "t") ? named_item(&args[0]) : -1;

    if (item < 0) {
        return "there is no such item";
    }
    put_bool(result, 0);
    if (Item_Kind(item) == ITEM_KIND_CARRIED && item_counts[item] != 0 && !game_status.bit6) {
        game_status.item_to_use = item;
        game_status.bit6 = TRUE;
        put_bool(result, 1);
    }
    return NULL;
}

/* ---- Items ------------------------------------------------------------------------------------------------------ */
/* (item, how many) all of them, or none when there are fewer */
static const char *take(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int item, carried;

    if (!takes(args, count, "ti") || args[1].number < 0) {
        return "take takes an item's name and a count";
    }
    item = named_item(&args[0]);
    carried = item >= 0 ? item_counts[item] : 0;
    put_bool(result, item >= 0 && args[1].number <= carried);
    if (item >= 0 && args[1].number <= carried) {
        item_counts[item] = (u8)(carried - (int)args[1].number);
    }
    return NULL;
}

/* A name in the game's codes, as UTF-8 */
static void put_game_name(PortVerdotValue *result, const void *codes, size_t bytes) {
    static char name[NAME_BYTES];

    port_game_text((const u16 *)codes, (int)(bytes / sizeof(u16)), name, sizeof(name));
    put_text(result, name);
}

static const char *item_title(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int item = takes(args, count, "t") ? named_item(&args[0]) : -1;

    if (item < 0) {
        return "there is no such item";
    }
    put_game_name(result, &item_name_defs[item], 0x30);
    return NULL;
}

/* (item) how many the player can carry: 0, there is no such item */
static const char *item_most(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int item;

    if (!takes(args, count, "t")) {
        return "item_most takes an item's name";
    }
    item = named_item(&args[0]);
    put_int(result, item < 0 ? 0 : Item_IsEquipment(item) ? 1 : 99);
    return NULL;
}

/* ---- Magic ------------------------------------------------------------------------------------------------------ */
/* The row of a magic a script names ("my-mod/frost", "12"), 0 none */
static int named_magic(const PortVerdotValue *args, int count) {
    int row = takes(args, count, "t") ? port_content_magic_row(args[0].text) : 0;

    return row > 0 && row < port_content_magic_limit() ? row : 0;
}

static const char *magic_title(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int row = named_magic(args, count);

    if (row == 0) {
        return "there is no such magic";
    }
    put_game_name(result, &fx_table[row], 0x34);
    return NULL;
}

/* (row) a mod's magic's name; nil for the game's own, which go by number */
static const char *magic_name(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    const char *name;

    if (!takes(args, count, "i")) {
        return "magic_name takes a row";
    }
    name = port_content_magic_name(clamp_int(args[0].number, 0, port_content_magic_limit()));
    if (name != NULL) {
        put_text(result, name);
    }
    return NULL;
}

/* The spell that a row is a level of: its place in spell_levels, NULL: not one that is learned */
static u8 *spell_of(int row) {
    int spell = (row - 1) / SPELL_LEVELS;

    return row > 0 && spell < SPELL_SCHOOLS * SPELLS_A_SCHOOL ? &spell_levels[0][0] + spell : NULL;
}

/* (magic) the level the player has its spell at, 0 not learned */
static const char *magic_level(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int row = named_magic(args, count);
    const u8 *spell = spell_of(row);

    put_int(result, spell != NULL ? *spell : ModMagic_IsLearned(row));
    return NULL;
}

/* (magic) learns its spell and those before it in its school, as the game keeps them in order, or a mod's magic; false: an item's */
static const char *teach_magic(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int row = named_magic(args, count);
    u8 *spell = spell_of(row);
    u8 *school;

    put_bool(result, spell != NULL || ModMagic_Learn(row));
    if (spell == NULL) {
        return NULL;
    }
    school = &spell_levels[0][0] + (spell - &spell_levels[0][0]) / SPELLS_A_SCHOOL * SPELLS_A_SCHOOL;
    for (; school <= spell; school++) {
        *school = *school == 0 ? 1 : *school;
    }
    return NULL;
}

/* (magic) a mod's, known no more; it leaves the hand too. False for one of the game's, which are never forgotten */
static const char *forget_magic(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int row = named_magic(args, count);

    put_bool(result, ModMagic_Forget(row));
    if (result->number && player_state.equipped_magic == row) {
        Hands_HoldSpell(0);
    }
    return NULL;
}

/* The row in the left hand, 0 none */
static const char *magic_in_hand(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    put_int(result, player_state.equipped_magic);
    return count == 0 ? NULL : "magic_in_hand takes nothing";
}

/* (magic, or "" none) a learned spell put in the left hand, at the level it is learned at, as the equipment screen does */
static const char *hold_magic(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int row = named_magic(args, count);
    const u8 *spell = spell_of(row);

    put_bool(result, 0);
    if (spell != NULL && *spell > 0) {
        row = (row - 1) / SPELL_LEVELS * SPELL_LEVELS + *spell;
        put_bool(result, Hands_HoldSpell(row));
        Sound_LoadMgBank(player_state.equipped_magic);
    } else if (ModMagic_IsLearned(row)) {
        put_bool(result, Hands_HoldSpell(row));
        Sound_LoadMgBank(player_state.equipped_magic);
    } else if (count == 1 && args[0].type == PORT_VERDOT_TEXT && args[0].text[0] == 0) {
        put_bool(result, Hands_HoldSpell(0));
    }
    return NULL;
}

/* (magic) as with the magic button: false when the player cannot now (the gauge, the MP) */
static const char *cast_magic(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int row = named_magic(args, count);
    int gauge = player_state.magic_gauge;

    if (row == 0) {
        return "there is no such magic";
    }
    Player_CastMagic(row);
    put_bool(result, gauge > 0 && player_state.magic_gauge == 0); /* (casting empties it) */
    return NULL;
}

/* (magic) cast for nothing, whatever the gauge has: the MP, the gauge and what it charges for stay as they are */
static const char *launch_magic(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    int row = named_magic(args, count);
    s32 mp = player_state.mp_now, gauge = player_state.magic_gauge, delay = player_state.magic_gauge_delay;
    int charging = player_state.charging_magic;

    if (row == 0) {
        return "there is no such magic";
    }
    player_state.mp_now = MOST_MP;
    player_state.magic_gauge = FULL_GAUGE;
    Player_CastMagic(row);
    put_bool(result, player_state.magic_gauge == 0); /* (casting empties it) */
    player_state.mp_now = mp;
    player_state.magic_gauge = gauge;
    player_state.magic_gauge_delay = delay;
    player_state.charging_magic = charging;
    return NULL;
}

const PortVerdotFunction verdot_player_functions[] = {
    {"player_get", player_get},
    {"player_set", player_set},
    {"player_gain_experience", player_gain_experience},
    {"player_heading", player_heading},
    {"player_turn", player_turn},
    {"player_equipped", player_equipped},
    {"equip", equip},
    {"use_item", use_item},
    {"take", take},
    {"item_title", item_title},
    {"item_most", item_most},
    {"magic_title", magic_title},
    {"magic_name", magic_name},
    {"magic_level", magic_level},
    {"teach_magic", teach_magic},
    {"forget_magic", forget_magic},
    {"magic_in_hand", magic_in_hand},
    {"hold_magic", hold_magic},
    {"cast_magic", cast_magic},
    {"launch_magic", launch_magic},
    {NULL, NULL},
};
