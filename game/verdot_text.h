/* verdot_text.h: PC-only. Lines of text a mod's script keeps on the picture (HolylandBehavior.show_text), in the game's font over the
   HUD (game/hud_packet.h). The game's thread. */
#ifndef KF_VERDOT_TEXT_H
#define KF_VERDOT_TEXT_H

#include "port/verdot.h"

extern const PortVerdotFunction verdot_text_functions[];

void VerdotText_Draw(void); /* GameLoop_DrawFrame, after the HUD */

#endif
