/* A Wii Remote and Nunchuk played with (port/sdk/wii_remote.c): to the rest of the port an SDL gamepad like any other, and
   beside it what no gamepad has, a pointer.

   The gamepad's buttons: A south, B east, 1 west, 2 north, C and Z the left and right shoulder, - back, + start, Home
   guide, the d-pad, and misc2 a swing. Its left stick is the Nunchuk's. Its right stick is the pointer in play: the view
   turns toward where it points, outside a calm zone, at the speeds any right stick has.

   The pointer is shown as a reticle in play, where magic goes (port_wii_remote_aim), and as an arrow in the menus that
   take pointing: there A clicks what is under it, or confirms as ever when nothing is, and the d-pad puts it away until
   the hand moves. Only while the remote is what the player used last.

   The main thread's, but port_wii_remote_mark. Nothing under a pad script. */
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

/* The pointer's mouse events, which only the menus over the game get, have this for their mouse (SDL_MouseID) */
#define WII_REMOTE_MOUSE 0x576969u

/* The arrow over the game's own menus (port/include/port/menu_pointer.h), in the window, 0 to 1 across and down; 0 when
   there is none. `clicking`: A is down on something. */
int port_wii_remote_arrow(double *x, double *y, int *clicking);

/* Where the reticle is in the game's picture, 0 to 1 across and down; 0: no reticle, magic goes where the view does */
int port_wii_remote_aim(float *x, float *y);

/* (any thread) What is drawn for the pointer now, and where in the window, 0 to 1 across and down, by the remote's newest
   report */
typedef enum { POINTER_MARK_NONE, POINTER_MARK_RETICLE, POINTER_MARK_ARROW } PointerMark;
PointerMark port_wii_remote_mark(float *x, float *y);

/* ---- Settings (settings.json "controls") -------------------------------------------------------- */
int port_wii_swing(void); /* a WiiSwingSensitivity (port/include/port/wii_swing.h) */
void port_wii_set_swing(int sensitivity);
int port_wii_calm_zone(void); /* percent of the way from the screen's middle to its edges, WII_CALM_ */
void port_wii_set_calm_zone(int percent);
int port_wii_bar_above(void); /* the sensor bar is above the screen, not below it */
void port_wii_set_bar_above(int above);

#ifdef __cplusplus
}
#endif

#endif
