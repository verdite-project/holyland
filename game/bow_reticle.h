/* bow_reticle.h: PC-only. A small mark where the bow's arrow will land (port_settings.bow_reticle, F1's Interface;
   issue 344). */
#ifndef GAME_BOW_RETICLE_H
#define GAME_BOW_RETICLE_H

/* (the game's thread, after Hud_Draw) draws it while the player draws a bow */
void BowReticle_Draw(void);

#endif
