/* coop_banks.h: PC-only. The sounds of the friends' weapons and spells in a co-op room. The game has only its own player's in sound
   memory (Sound_LoadSwBank, Sound_LoadMgBank); these are the same files for the others, in driver voices and sound memory the game
   leaves free, heard from where they are. The game's thread. */
#ifndef COOP_BANKS_H
#define COOP_BANKS_H

#include "common.h"

typedef enum {
    COOP_BANK_WEAPON, /* by PlayerState.weapon */
    COOP_BANK_SPELL   /* by the magic table's row; only some have sounds of their own */
} CoopBankKind;

/* Each frame it may be needed: has it loaded, and keeps it so. 0: it has no file, or there is no room for it now */
int CoopBanks_Want(CoopBankKind kind, int number);
/* Its sound (the bank's program) at a place in the world, if it is loaded */
void CoopBanks_Play(CoopBankKind kind, int number, int sound, const f32 place[3]);
/* (sound/sound_game.c, Sound_Init) The driver has let go of every voice: none is loaded */
void CoopBanks_Forget(void);
/* (Sound_SetBankVolumes) An event turns the game's sounds down, or up again */
void CoopBanks_SetVolume(int level);

#endif
