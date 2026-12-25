/* verdot_player.h: PC-only. What mods' scripts may ask of the player and what they carry. The game's thread. */
#ifndef KF_VERDOT_PLAYER_H
#define KF_VERDOT_PLAYER_H

#include "port/verdot.h"

extern const PortVerdotFunction verdot_player_functions[];

#define VERDOT_WEAPON_SLOT 8 /* after those of PlayerState.equipment, 0 to 7 */

/* What is worn in a slot, or in hand: the item's number, -1 nothing */
int VerdotPlayer_ItemIn(int slot);
/* Its name in mods' files, "" nothing. Good until the next call */
const char *VerdotPlayer_NameIn(int slot);

#endif
