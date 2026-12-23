/* mod_magic.h: PC-only. The magic mods add (port/include/port/content.h) as the player learns it: known or not, without the levels the
   game's own spells have. The game's spells are rows 1 to 90 of param/magic.prm, three to each of spell_levels' slots; a mod's row is past
   them, afresh at each start, so it is never written to a file by number. The game's thread. */
#ifndef KF_MOD_MAGIC_H
#define KF_MOD_MAGIC_H

#include "common.h"
#include "ui/menu.h"

#define GAME_SPELLS 91 /* rows of the game's that are learned, 0 none among them */

int ModMagic_Is(s32 row);        /* a mod's */
int ModMagic_IsLearned(s32 row); /* 0 for one of the game's: those are in spell_levels */
/* The first learned that is cast in play (0) or from the item menu (1), as FxTableEntry.item_menu_magic has it; 0 none */
s32 ModMagic_FirstLearned(int item_menu_magic);
int ModMagic_Learn(s32 row);     /* 0: it is not a mod's */
int ModMagic_Forget(s32 row);
void ModMagic_ForgetAll(void);   /* Game_ResetProgress */
s32 ModMagic_Limit(void);        /* one past the last there is */

/* Its row in the menus' rings: spell_entries' for one of the game's */
MenuItem *ModMagic_Entry(s32 row);
void ModMagic_SetUpEntries(void); /* Menu_Init */
/* The number in the names of its model in the menus (menu/select/m%04d.mod) and of its sounds (snd/mg%03d): the game's own one's, or that of
   the spell a mod's is like; 0, which is none's, when it is like no spell */
s32 ModMagic_FileNumber(s32 row);
s32 ModMagic_TextNumber(s32 row); /* the message that describes it: a mod's own, else that of the one it is like */

#endif
