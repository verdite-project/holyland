/* quicksave.h: PC-only. What co-op (game/coop.c) uses of the quick save's code (game/quicksave.c): the game as its save
   image, in memory, and the session started again from one. */
#ifndef GAME_QUICKSAVE_H
#define GAME_QUICKSAVE_H

#include "common.h"

#define QUICK_IMAGE_SIZE 0x20000

/* Why a quick load (first) or a quick save (second) cannot be now; NULL: it can */
const char *Quick_WhyNotInPlay(void);
const char *Quick_WhyNotNow(void);
/* The game as it is now, QUICK_IMAGE_SIZE bytes */
void Quick_TakeImage(u8 *image);
/* Leaves play and starts again from an image Quick_TakeImage made */
void Quick_RestartFrom(const u8 *image);
/* Leaves play and starts again as the game is now, on `map` with the player where PlayerState has it, on the floor there */
void Quick_RestartOnMap(int map);
/* 1: the loaded maps' live state is not the game's any more, and no image takes it; 0: as before */
void Quick_NoLiveMaps(int none);

#endif
