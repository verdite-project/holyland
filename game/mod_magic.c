/* mod_magic.c: PC-only (game/mod_magic.h). */
#include <string.h>

#include "effect/effect.h"
#include "ui/message.h"
#include "port/content.h"
#include "mod_magic.h"

extern FxTableEntry fx_table[];
extern MenuItem spell_entries[GAME_SPELLS];

static u8 learned[PORT_CONTENT_MAGIC_ROOM];
static MenuItem entries[PORT_CONTENT_MAGIC_ROOM];

int ModMagic_Is(s32 row) {
    return row >= GAME_SPELLS && port_content_magic_name(row) != NULL;
}

int ModMagic_IsLearned(s32 row) {
    return ModMagic_Is(row) && learned[row];
}

s32 ModMagic_FirstLearned(int item_menu_magic) {
    s32 row;

    for (row = GAME_SPELLS; row < ModMagic_Limit(); row++) {
        if (ModMagic_IsLearned(row) && fx_table[row].item_menu_magic == item_menu_magic) {
            return row;
        }
    }
    return 0;
}

int ModMagic_Learn(s32 row) {
    if (!ModMagic_Is(row)) {
        return 0;
    }
    learned[row] = 1;
    return 1;
}

int ModMagic_Forget(s32 row) {
    if (!ModMagic_Is(row)) {
        return 0;
    }
    learned[row] = 0;
    return 1;
}

void ModMagic_ForgetAll(void) {
    memset(learned, 0, sizeof(learned));
}

s32 ModMagic_Limit(void) {
    return port_content_magic_limit();
}

MenuItem *ModMagic_Entry(s32 row) {
    return row < GAME_SPELLS ? &spell_entries[row] : &entries[row];
}

void ModMagic_SetUpEntries(void) {
    s32 row;

    for (row = GAME_SPELLS; row < ModMagic_Limit(); row++) {
        entries[row].item_number = (s16)row;
        entries[row].definition = &fx_table[row];
        entries[row].group = 1;
    }
}

s32 ModMagic_FileNumber(s32 row) {
    s32 like = ModMagic_Is(row) ? port_content_magic_like(row) : row;

    return like >= 0 && like < GAME_SPELLS ? like : 0;
}

s32 ModMagic_TextNumber(s32 row) {
    s32 own = ModMagic_Is(row) ? port_content_magic_text(row) : 0;

    return own != 0 ? own : MSG_MAGIC_TEXT_FIRST + ModMagic_FileNumber(row);
}
