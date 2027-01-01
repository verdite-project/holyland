/* A Wii Remote and Nunchuk played with (port/sdk/wii_remote.c): to the rest of the port an SDL gamepad like any other, and
   beside it what no gamepad has, a pointer.

   The gamepad's buttons: A south, B east, 1 west, 2 north, C and Z the left and right shoulder, - back, + start, Home
   guide, the d-pad, misc2 a swing of the remote and misc5 one of the Nunchuk. Its left stick is the Nunchuk's. Its
   right stick is the pointer in play: the view turns toward where it points, outside a calm zone, at the speeds any
   right stick has.

   While a swing of the remote is bound to something, the pointer waits as the remote is swung; while it is not, the
   remote only points, however quickly it moves.

   The pointer is play's alone, shown as a reticle, where magic goes (port_wii_remote_aim), while the remote is what the
   player used last. Every menu is the d-pad's.

   The main thread's, but for what says any thread. Nothing under a pad script. */
#ifndef PORT_WII_REMOTE_H
#define PORT_WII_REMOTE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void port_wii_remote_start(void);
/* (each poll, before SDL's events are read) */
void port_wii_remote_poll(void);

/* Whether this controller (an SDL_JoystickID) is the Wii Remote */
int port_wii_remote_is(uint32_t joystick);
int port_wii_remote_connected(void);

/* Where the reticle is in the game's picture, 0 to 1 across and down; 0: no reticle, magic goes where the view does */
int port_wii_remote_aim(float *x, float *y);

/* (any thread) Where the reticle is drawn in the window, 0 to 1 across and down, by the remote's newest report; 0: nowhere */
int port_wii_remote_reticle(float *x, float *y);
/* (any thread) How fast it turns the view, each axis -1 to 1 (y down): 0 in the calm zone */
void port_wii_remote_turn(float *x, float *y);

/* (any thread; samples under the audio lock) The remote's speaker: whether a sound given now would be heard, and samples for it, at WII_SPEAKER_HZ
   (port/include/port/wii_speaker.h). It has the sounds of the weapon hand (port/include/port/hand_sounds.h), which the main
   speakers play as well. */
int port_wii_speaker_listens(void);
void port_wii_speaker_play(const int16_t *samples, int count);

/* ---- Settings (settings.json "controls") -------------------------------------------------------- */
int port_wii_swing(void); /* of either hand: a WiiSwingSensitivity (port/include/port/wii_swing.h) */
void port_wii_set_swing(int sensitivity);
int port_wii_calm_zone(void); /* percent of the way from the screen's middle to its edges, WII_CALM_ */
void port_wii_set_calm_zone(int percent);
int port_wii_bar_above(void); /* the sensor bar is above the screen, not below it */
void port_wii_set_bar_above(int above);
#define WII_SPEAKER_VOLUME_DEFAULT 70
int port_wii_speaker_volume(void); /* percent; 0: off */
void port_wii_set_speaker_volume(int percent);

#ifdef __cplusplus
}
#endif

#endif
