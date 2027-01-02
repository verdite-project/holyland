/* quicksave.h: PC-only. What the rest of the game's side uses of the quick save's code (game/quicksave.c). */
#ifndef GAME_QUICKSAVE_H
#define GAME_QUICKSAVE_H

#define QUICK_IMAGE_SIZE 0x20000 /* of save_image (core/game.c) */

/* Why the game cannot be saved now; NULL: it can */
const char *Quick_WhyNotNow(void);

#endif
