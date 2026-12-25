/* mod_save.h: PC-only. The game's side of what mods add to a save (port/include/port/mod_save.h): the image the game
   writes has only what the game without mods knows. Called by core/game.c (in patches/) and game/quicksave.c. */
#ifndef KF_MOD_SAVE_H
#define KF_MOD_SAVE_H

void ModSave_NewGame(void);     /* Game_ResetProgress: nothing of the last game's */
void ModSave_BeforeWrite(void); /* Game_WriteSaveImage, the maps' flags filed: the mods' part taken out of the game */
void ModSave_AfterWrite(void);  /* and put back */
void ModSave_AfterRead(void);   /* Game_ReadSaveImage: the mods' part put in */
void ModSave_Poll(void);        /* once a frame in play: where the player stands in the disc's maps */

#endif
