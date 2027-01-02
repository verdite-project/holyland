/* randomizer.h: PC-only. The game's side of a randomized save (port/include/port/randomizer.h). In a normal game none of
   these does anything. */
#ifndef GAME_RANDOMIZER_H
#define GAME_RANDOMIZER_H

#include "common.h"

/* Title_Run, each frame, with what it is about to return (0: it goes on): New Game's 1 in place of 0 when a randomized game
   was created in the menu */
int Randomizer_PollTitle(int result);
/* Quick_PollGame, each frame of play: writes the save of a game just created, once the player can move */
void Randomizer_PollGame(void);
/* What the save and load lists say of a randomized save (a SaveInfo's), in the game font's codes; NULL for a normal one */
const u16 *Randomizer_SaveMark(const void *save_info);
/* (game/saves.c) marks the record of a save as a randomized one's, or not */
void Randomizer_MarkSave(void *save_info);

/* GameLoop_ResetSystems, a new game's items and shops just set up */
void Randomizer_NewGame(void);
/* Game_WriteSaveImage, the image written; and Game_ReadSaveImage */
void Randomizer_WriteSave(u8 *image);
void Randomizer_ReadSave(const u8 *image);
/* Map_ParseFile, a slot's map file in memory */
void Randomizer_MapRead(int slot);
/* MapItem_FindModelSource, for a kind the slot's map has no model of: an ItemModelSource, or NULL */
void *Randomizer_FindModelSource(int kind);
/* Experience or gold, times what the save was made with */
int Randomizer_Reward(int amount);
int Randomizer_WandsAnywhere(void);

/* How far into a save image there is something of ours or the game's, for the quick save's file */
u32 Randomizer_ImageSize(const u8 *image, u32 games_size);

#endif
