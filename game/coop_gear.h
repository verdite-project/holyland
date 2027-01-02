/* coop_gear.h: PC-only. The party has one of each weapon and worn item (coop_pack.h), so one player at a time has it on, by the
   host's word. In the others' lists it stands grey, with who has it, and cannot be put on, sold or given to the smith. Whoever
   leaves the room leaves it in the pack. Nobody is without a weapon: the bare hands are everyone's.

   All on the game's thread. Outside a room nothing is anyone else's. */
#ifndef COOP_GEAR_H
#define COOP_GEAR_H

#include "common.h"
#include "ui/menu_draw.h"

/* PlayerState's numbers; for what a guest had on when it was last in a host's world */
typedef struct {
    u8 weapon, equipment[8];
} CoopOutfit;
int CoopOutfit_Valid(const CoopOutfit *outfit); /* each in its own place */
void CoopGear_Read(CoopOutfit *outfit);
void CoopGear_TakeAllOff(void);
/* What of it the pack still has and no one else has on */
void CoopGear_PutOn(const CoopOutfit *outfit);

/* Each vblank, menus too: the others are told what is on */
void CoopGear_Tell(void);
/* The main loop: what another was quicker to put on, and what is not in the pack any more, comes off */
void CoopGear_Keep(void);

/* The menus and the hands mod (game/hands.c) */
int CoopGear_AnothersNow(int item);
/* Cross on a thing another has on: 1, and the player has been told who */
int CoopGear_Refuses(int item);
/* A row of the menus' lists at the pen: the name in grey and whose it is, in at most `columns`. 0: no one else's, and nothing drawn */
int CoopGear_DrawName(int item, int columns);
/* The equipment screen: the name of who else has the piece shown on, beside its mark of being on (the E) */
void CoopGear_DrawWearer(int item);
/* `colour` for the piece and its name there: half as bright when another has it on */
ColorBytes CoopGear_Dim(int item, ColorBytes colour);
/* A part of that screen: 1 when it was the mark and is drawn, in the colour of this player (`worn`) or of who else has the item on.
   0: for the game to draw (any other part, no one's, or no room) */
int CoopGear_DrawMark(const SpritePacket *part, int item, int worn, int alpha);

#endif
