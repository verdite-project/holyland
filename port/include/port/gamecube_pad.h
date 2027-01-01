/* GameCube-shaped controllers that say they are another kind (port/sdk/gamecube_pad.c). Over its 2.4 GHz receiver
   8BitDo's has the USB numbers and buttons of their Xbox-like Ultimate 2: B and X are each other's place, and L and R
   pulled to the click press L3 and R3. Only the name its USB device gives tells the two apart. SDL is given a mapping
   that makes it the GameCube controller it is, so its buttons, pictures and presets are those of any other. */
#ifndef PORT_GAMECUBE_PAD_H
#define PORT_GAMECUBE_PAD_H

#include <stddef.h>
#include <stdint.h>

/* An Xbox-like SDL mapping as a GameCube controller's, into `out`: B left and X right of A, the triggers' clicks SDL's
   own for them (misc3, misc4), the type "gamecube". 0, and nothing to use in `out`, when it is one already, does not
   fit, or is no mapping. */
int gamecube_pad_mapping(const char *mapping, char *out, size_t size);

/* (main thread) A controller (an SDL_JoystickID) has connected: gives SDL that mapping if it is one of these; nothing the
   second time. Switched on while the game runs, it connects before the part of it that has the name does (80 ms before,
   on Linux), so port_gamecube_pad_poll, at each poll of the pad, looks again a few times in the next seconds. */
void port_gamecube_pad_connected(uint32_t joystick);
void port_gamecube_pad_poll(void);

#endif
