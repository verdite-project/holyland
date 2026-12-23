/* verdot_film.h: PC-only. A mod's film: the picture is seen from where its scripts put the camera, and the player stands where they are and
   is not hurt, as in the game's own scenes (GameStatus.player_control, camera_mode). The game's thread. */
#ifndef KF_VERDOT_FILM_H
#define KF_VERDOT_FILM_H

#include "port/verdot.h"

extern const PortVerdotFunction verdot_film_functions[];

int VerdotFilm_IsOn(void);

/* Each game frame the world goes on in, `seconds` after the last: the camera on its way. The film is over when the player has gone to
   another map, something else has given them back their control, or its last shot is a minute old. */
void VerdotFilm_Frame(f32 seconds);

#endif
