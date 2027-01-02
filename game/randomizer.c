/* randomizer.c: PC-only. The game's side of a randomized save (game/randomizer.h).

   The save image (core/game.c) has room to spare: the game's data and its sums end at 0x14301 of the 0x15400 bytes a save
   keeps, and the rest is written as zeros. The block is at the end of it, with a sum of its own, so the image's form is
   the one it always had. */
#include "randomizer.h"

#include <string.h>

#include "model/model.h"
#include "map/map.h"
#include "map_object/map_object.h"
#include "core/game.h"
#include "core/state.h"
#include "save/save_card.h"
#include "quicksave.h"
#include "saves.h"
#include "port/own_text.h"
#include "port/player_ui.h"
#include "port/platform.h"
#include "port/randomizer.h"

#define KIND_SAVE_POINT 20 /* MapObject_UpdateSavePoint */
#define SAVED_BYTES 0x15400
#define SAVE_MARK_AT 0 /* in SaveInfo.pad2C, which the game leaves 0 */
#define MARK_CODES 32
#define BLOCK_AT (SAVED_BYTES - PORT_RANDOMIZER_BLOCK_SIZE)

extern u8 trade_stock_1[], trade_stock_2[], trade_stock_3[], trade_stock_4[];
extern u8 item_counts[];
extern MapSlot map_slots[];
extern MapSlotMemory map_slot_memory[2];
extern int current_map_slot;
extern s32 map_object_counts[2];
extern MapObject map_slot_objects[][0x200];
extern GameStatus game_status;

static u8 block[PORT_RANDOMIZER_BLOCK_SIZE]; /* the game in play's (in the program's .bss, so a save state holds it) */

static const PortRandomizerOptions *options(void) {
    port_randomizer_use(block); /* (a save state may have changed it) */
    return port_randomizer_current();
}

#define TITLE_GOES_ON 0
#define TITLE_NEW_GAME 1
int Randomizer_PollTitle(int result) {
    if (result != TITLE_GOES_ON) {
        port_randomizer_title_left();
        return result;
    }
    return port_randomizer_title() ? TITLE_NEW_GAME : TITLE_GOES_ON;
}

/* The area a save made where the game starts is listed under: the one of the map's save point */
static void name_area(void) {
    const MapObject *objects = map_slot_objects[current_map_slot & 1];
    int i;

    for (i = 0; i < map_object_counts[current_map_slot & 1]; i++) {
        if (objects[i].definition != NULL && objects[i].source != NULL && objects[i].definition->kind == KIND_SAVE_POINT) {
            game_status.save_area = MAP_OBJECT_WORDS(&objects[i])->kind_param_0;
            return;
        }
    }
}

void Randomizer_PollGame(void) {
    static int save = -1;
    const int asked = port_randomizer_take_save();

    if (asked >= 0) {
        save = asked;
    }
    if (save < 0 || Quick_WhyNotNow() != NULL) {
        return;
    }
    name_area();
    port_player_ui_notice(port_own_text(Saves_WriteGame(save) ? OWN_WORD("Game saved.") : OWN_WORD("The game could not be saved.")), 4000);
    save = -1;
}

void Randomizer_MarkSave(void *save_info) {
    ((SaveInfo *)save_info)->pad2C[SAVE_MARK_AT] = port_randomizer_current() != NULL;
}

const u16 *Randomizer_SaveMark(const void *save_info) {
    static u16 text[MARK_CODES];

    if (!((const SaveInfo *)save_info)->pad2C[SAVE_MARK_AT]) {
        return NULL;
    }
    port_own_glyphs(OWN_WORD("Randomized"), text, MARK_CODES);
    return text;
}

void Randomizer_NewGame(void) {
    u8 *const stock[PORT_RANDOMIZER_SHOPS] = {trade_stock_1, trade_stock_2, trade_stock_3, trade_stock_4};

    port_randomizer_new_game(block, stock, item_counts);
    port_randomizer_use(block);
}

void Randomizer_WriteSave(u8 *image) {
    memcpy(image + BLOCK_AT, block, sizeof(block));
}

void Randomizer_ReadSave(const u8 *image) {
    memcpy(block, image + BLOCK_AT, sizeof(block));
    if (!port_randomizer_use(block)) {
        port_event("randomizer: the save's list is damaged; its maps are the disc's");
        memset(block, 0, sizeof(block));
    }
}

void Randomizer_MapRead(int slot) {
    if (options() != NULL) {
        port_randomizer_map_read(map_slots[slot].tag, (u8 *)map_slot_memory[slot].file_base, (size_t)map_slots[slot].rounded_file_size);
    }
}

void *Randomizer_FindModelSource(int kind) {
    static ItemModelSource found; /* (read at once by who asks) */

    if (options() == NULL || !port_randomizer_model(kind, &found.model_data, &found.texture)) {
        return NULL;
    }
    return &found;
}

int Randomizer_Reward(int amount) {
    const PortRandomizerOptions *o = options();

    return o != NULL ? (int)((s64)amount * o->reward_tenths / 10) : amount;
}

int Randomizer_WandsAnywhere(void) {
    const PortRandomizerOptions *o = options();

    return o != NULL && o->wands_anywhere;
}

u32 Randomizer_ImageSize(const u8 *image, u32 games_size) {
    return image[BLOCK_AT] != 0 ? SAVED_BYTES : games_size;
}
