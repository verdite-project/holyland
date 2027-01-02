/* PC-only: see coop_gear.h. */
#include "coop_gear.h"

#include <stdio.h>
#include <string.h>

#include "gfx/gs.h"
#include "item/item.h"
#include "player/player.h"
#include "port/automap.h"
#include "port/coop.h"
#include "port/own_text.h"
#include "port/player_ui.h"
#include "ui/menu.h"
#include "ui/menu_draw.h"

#define SOUND_REFUSED 3
#define TOLD_MS 3000
#define NAME_GLYPHS (int)(sizeof(item_name_defs[0]) / 2)
#define WEARER_LETTERS 16
#define MARK_HANDLER 2 /* of the equipment screen's parts, the one drawn only for a thing that is on: MenuSprite_OnlySlot, */
#define MARK_SLOT 0    /* which Menu_UpdateEquip gives 0 for it */

extern PlayerState player_state;
extern u8 item_counts[ITEM_COUNT];
extern GameDefinition item_name_defs[ITEM_COUNT];
extern LevelRecord weapon_level_records[];
extern LevelRecord worn_item_level_records[];
extern ColorBytes menu_draw_color;
void Player_RecomputeStats(void);
void Player_LoadArmModels(void);
void Player_PickChargingMagic(void);
s32 Sound_PlayMenu(s32 sound);

/* By PlayerState.equipment's order: the number of an empty place, and the item that stands for it */
static const s16 empty_item[8] = {ITEM_SHIELD_NONE,   ITEM_HELM_NONE, ITEM_ARMOR_NONE,    ITEM_GAUNTLET_NONE,
                                  ITEM_BOOT_NONE,     ITEM_RING_NONE, ITEM_BRACELET_NONE, ITEM_AMULET_NONE};
_Static_assert(EQUIP_SHIELD == 0 && EQUIP_HELM == 1 && EQUIP_ARMOR == 2 && EQUIP_GAUNTLET == 3 && EQUIP_BOOT == 4 && EQUIP_RING == 5 &&
                   EQUIP_BRACELET == 6 && EQUIP_AMULET == 7,
               "empty_item's order");

/* ---- What this player has on ---- */

static int weapon_item(int weapon) {
    return weapon != 0 ? ITEM_WEAPON_FIRST + weapon : 0;
}

static int worn_item(int place, int number) {
    return ITEM_WORN_FIRST + number != empty_item[place] ? ITEM_WORN_FIRST + number : 0;
}

int CoopOutfit_Valid(const CoopOutfit *outfit) {
    int place;

    for (place = 0; place < 8; place++) {
        int next = place < 7 ? empty_item[place + 1] : ITEM_COUNT, item = ITEM_WORN_FIRST + outfit->equipment[place];

        if (item < empty_item[place] || item >= next) {
            return 0;
        }
    }
    return outfit->weapon < ITEM_WORN_FIRST - ITEM_WEAPON_FIRST;
}

void CoopGear_Read(CoopOutfit *outfit) {
    outfit->weapon = player_state.weapon;
    memcpy(outfit->equipment, player_state.equipment, sizeof(outfit->equipment));
}

void CoopGear_TakeAllOff(void) {
    int place;

    player_state.weapon = 0;
    for (place = 0; place < 8; place++) {
        player_state.equipment[place] = (u8)(empty_item[place] - ITEM_WORN_FIRST);
    }
}

static int in_pack(int item) {
    const LevelRecord *record =
        item < ITEM_WORN_FIRST ? &weapon_level_records[item - ITEM_WEAPON_FIRST] : &worn_item_level_records[item - ITEM_WORN_FIRST];

    return item_counts[item] != 0 && !record->in_smith_rings;
}

static int may_have_on(int item) {
    return item == 0 || (in_pack(item) && !CoopGear_AnothersNow(item));
}

void CoopGear_PutOn(const CoopOutfit *outfit) {
    int place;

    if (may_have_on(weapon_item(outfit->weapon))) {
        player_state.weapon = outfit->weapon;
    }
    for (place = 0; place < 8; place++) {
        if (may_have_on(worn_item(place, outfit->equipment[place]))) {
            player_state.equipment[place] = outfit->equipment[place];
        }
    }
}

/* ---- The room's word ---- */

void CoopGear_Tell(void) {
    u16 gear[PORT_COOP_GEAR_SLOTS];
    int place;

    gear[0] = (u16)weapon_item(player_state.weapon);
    for (place = 0; place < 8; place++) {
        gear[1 + place] = (u16)worn_item(place, player_state.equipment[place]);
    }
    port_coop_wear(gear);
}

int CoopGear_AnothersNow(int item) {
    return item > ITEM_WEAPON_FIRST && port_coop_worn_by_another(item, NULL, 0);
}

static void say_whose(int item) {
    char name[64], text[120];

    if (port_coop_worn_by_another(item, name, sizeof(name))) {
        snprintf(text, sizeof(text), port_own_text(OWN_WORD("Worn by %s")), name);
        port_player_ui_notice(text, TOLD_MS);
    }
}

int CoopGear_Refuses(int item) {
    if (!CoopGear_AnothersNow(item)) {
        return 0;
    }
    Sound_PlayMenu(SOUND_REFUSED);
    say_whose(item);
    return 1;
}

/* Lost to who was quicker: says so, since it was on a moment ago */
static void say_taken(int item) {
    char name[64], piece[96], text[200];

    if (port_coop_worn_by_another(item, name, sizeof(name))) {
        Automap_ItemName(item, piece, sizeof(piece));
        snprintf(text, sizeof(text), port_own_text(OWN_WORD("%s is worn by %s")), piece, name);
        port_player_ui_notice(text, TOLD_MS);
    }
}

void CoopGear_Keep(void) {
    int weapon = weapon_item(player_state.weapon), arms = 0, changed = 0, place;

    if (!may_have_on(weapon) && player_state.item_action_step == 0) { /* (a blow under way is ended first) */
        say_taken(weapon);
        player_state.weapon = 0;
        player_state.power_gauge = 0;
        Player_PickChargingMagic();
        arms = changed = 1;
    }
    for (place = 0; place < 8; place++) {
        int item = worn_item(place, player_state.equipment[place]);

        if (!may_have_on(item)) {
            say_taken(item);
            player_state.equipment[place] = (u8)(empty_item[place] - ITEM_WORN_FIRST);
            arms |= place == EQUIP_SHIELD || place == EQUIP_GAUNTLET;
            changed = 1;
        }
    }
    if (!changed) {
        return;
    }
    Player_RecomputeStats();
    player_state.hp_now = player_state.hp_now > player_state.hp_max ? player_state.hp_max : player_state.hp_now;
    player_state.mp_now = player_state.mp_now > player_state.mp_max ? player_state.mp_max : player_state.mp_now;
    if (arms) {
        Player_LoadArmModels();
    }
}

/* ---- The menus ---- */

/* " (Guyra)" in the menus' half-width glyphs, which are ASCII's (0x0800 + (character - 0x20)); what does not fit is left out */
static int put_wearer(u16 *text, const char *name, int columns) {
    int count = 0, letters = 0;

    if (columns < 5) {
        return 0;
    }
    text[count++] = 0x0800;
    text[count++] = 0x0800 | ('(' - 0x20);
    for (; *name != 0 && count < columns - 1 && letters < WEARER_LETTERS; name++) {
        if (((u8)*name & 0xC0) != 0x80) { /* (any other letter is a question mark, as over its head) */
            text[count++] = (u16)(0x0800 | (((u8)*name < 0x80 ? *name : '?') - 0x20));
            letters++;
        }
    }
    text[count++] = 0x0800 | (')' - 0x20);
    return count;
}

static void draw_grey(u16 *text) {
    ColorBytes grey = menu_draw_color;

    grey.red = grey.green = grey.blue = 0x40;
    MenuText_SetColor(grey);
    MenuText_DrawLine(text, 0x1A);
    MenuText_SetColor(menu_draw_color);
}

/* (the mark's picture is violet, about this colour; a tint takes a part of it to at most twice as much) */
static u8 tint(int wanted, int picture) {
    int by = wanted * 0x80 / picture;

    return (u8)(by < 0xFF ? by : 0xFF);
}

ColorBytes CoopGear_Dim(int item, ColorBytes colour) {
    if (CoopGear_AnothersNow(item)) {
        colour.red /= 2;
        colour.green /= 2;
        colour.blue /= 2;
    }
    return colour;
}

int CoopGear_DrawMark(const SpritePacket *part, int item, int worn, int alpha) {
    PortCoopColour colour;
    SpritePacket mark;

    if (part->handler_index != MARK_HANDLER || part->slot != MARK_SLOT || (!worn && !CoopGear_AnothersNow(item)) ||
        !port_coop_wearer_colour(worn ? 0 : item, &colour)) {
        return 0;
    }
    mark = *part;
    mark.red = tint(colour.red, 150);
    mark.green = tint(colour.green, 110);
    mark.blue = tint(colour.blue, 190);
    MenuSprite_Draw((sptr)&mark, mark.handler_index + 1000, MARK_SLOT, alpha);
    return 1;
}

int CoopGear_DrawName(int item, int columns) {
    const u16 *from = (const u16 *)&item_name_defs[item];
    u16 text[NAME_GLYPHS + WEARER_LETTERS + 5];
    char name[64];
    int length, shown = 0;

    if (item <= ITEM_WEAPON_FIRST || !port_coop_worn_by_another(item, name, sizeof(name))) {
        return 0;
    }
    for (length = 0; length < NAME_GLYPHS && from[length] != 0xFFFF && !(from[length] & 0x8000); length++) {
        text[length] = from[length];
        shown += !(from[length] & 0x4000); /* (0x4000: a change of colour, not a glyph) */
    }
    length += put_wearer(&text[length], name, columns - shown);
    text[length] = 0xFFFF;
    draw_grey(text);
    return 1;
}

void CoopGear_DrawWearer(int item) {
    u16 text[WEARER_LETTERS + 5];
    GsPackedWord pen;
    char name[64];

    if (item <= ITEM_WEAPON_FIRST || !port_coop_worn_by_another(item, name, sizeof(name))) {
        return;
    }
    text[put_wearer(text, name, WEARER_LETTERS + 3)] = 0xFFFF; /* (begins with a space) */
    pen.raw = 0x000A875082907140; /* (to the right of the mark) */
    MenuText_SetPen(pen);
    MenuText_SetColor(menu_draw_color); /* (over the piece's model grey could not be read) */
    MenuText_DrawLine(text, 0x1A);
}
