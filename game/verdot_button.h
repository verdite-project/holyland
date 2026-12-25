/* verdot_button.h: PC-only. A mod's own menu (HolylandGame.next_button): the game held still, as while an item is picked up, until the
   player presses a button. The game's thread. */
#ifndef KF_VERDOT_BUTTON_H
#define KF_VERDOT_BUTTON_H

#include "port/verdot.h"

extern const PortVerdotFunction verdot_button_functions[]; /* hold_for_button */

int VerdotButton_Frame(void); /* each game frame: 1 while the game is held for one */

#endif
