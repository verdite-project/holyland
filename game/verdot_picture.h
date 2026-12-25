/* verdot_picture.h: PC-only. Pictures a mod's script keeps on the screen (HolylandBehavior.show_picture) and the game's HUD hidden for them
   (HolylandGame.show_hud). The list of them is the port's (port/include/port/screen_pictures.h). The game's thread. */
#ifndef KF_VERDOT_PICTURE_H
#define KF_VERDOT_PICTURE_H

#include "port/verdot.h"

extern const PortVerdotFunction verdot_picture_functions[]; /* show_picture, hide_picture, show_hud */

void VerdotPicture_Draw(void); /* GameLoop_DrawFrame, after the HUD and before the mods' texts */

#endif
