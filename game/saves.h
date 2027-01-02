/* saves.h: PC-only. What the port asks of the saves (game/saves.c) besides what the game's own screens do
   (save/save_card.h). */
#ifndef GAME_SAVES_H
#define GAME_SAVES_H

/* Writes the game as it is now to save `save` (0 to 2), as a save point would. 0: it could not be written */
int Saves_WriteGame(int save);

#endif
