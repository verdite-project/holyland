/* coop_growth.h: PC-only. What a co-op room's party has grown to. The players are one adventurer in several bodies: one sum of
   experience and the level by it, one HP, MP, strength and magic to be had, one skill with the bare hands, the same spells at
   the same levels. Whoever fights, casts or eats a fruit does it for all. What is left of HP and MP is each player's own.
   (A weapon's skill and wear are the weapon's: coop_pack.h.)

   Two players' gains at one moment add up. What a level gives comes from the sum of experience on each machine, and only what was
   trained and eaten is told, so that a level is not had once for every player. The game's thread. */
#ifndef COOP_GROWTH_H
#define COOP_GROWTH_H

#include "port/coop.h"

/* A room is entered, or its world comes anew, with the game's own as this player starts with it: before the regions are shared */
void CoopGrowth_Begin(void);
#define COOP_GROWTH_REGIONS 3
void CoopGrowth_Regions(PortCoopRegion regions[COOP_GROWTH_REGIONS]);
/* A guest, the host's world in the regions: as grown as the party. Says nothing on the screen */
void CoopGrowth_Arrive(void);

/* This machine's gains, before the others' come in, and theirs put in the game after ("Level UP") */
void CoopGrowth_Tell(void);
void CoopGrowth_Hear(void);

/* The spell, which may be one of an earlier level, as the party has it now; 0: it has not learned it */
int CoopGrowth_SpellNow(int spell);

#endif
