/* Ready-made controller bindings (port/sdk/controller_presets.c), chosen on Key Bindings: a preset fills the
   controller's two slots of every action, on any controller, and each stays the player's to change after. Keys and mouse
   buttons are left alone, and nothing chooses a preset but the player.

       Default    the PS2's layout, the port's default bindings
       GameCube   for a controller with one shoulder button, no Select and no sticks to press:
                  B attack, R magic, A use, L run (by how far it is pulled; pressed to its click, whole and until the
                  player stops), Y the shortcut, X the game's menu, Z the map, the d-pad the hands' as ever; in menus
                  A confirms, B goes back and so does X, which opened them, Y and Z are Square and Triangle, L and R
                  change the page

       Wii Remote for a Wii Remote and Nunchuk (port/include/port/wii_remote.h), the remote's hand only pointing: a swing
                  of the Nunchuk attacks, and so does C; B magic, where the reticle is; A use, Z run (held), - the
                  shortcut, + the game's menu, 1 the map, 2 the minimap, Home the player menu, the d-pad the hands';
                  in menus A confirms, B goes back and so does +, 1 and 2 are Square and Triangle, C and Z change the
                  page

   GameCube expects the C-stick to look and side steps on the control stick, Wii Remote the same of
   the pointer and the Nunchuk: the player menu turns twin-stick on with them. A new preset is an id and its lines in the table. */
#ifndef PORT_CONTROLLER_PRESETS_H
#define PORT_CONTROLLER_PRESETS_H

#include "port/controls.h" /* BINDING_SLOTS */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CONTROLLER_PRESET_DEFAULT,
    CONTROLLER_PRESET_GAMECUBE,
    CONTROLLER_PRESET_WII_REMOTE,
    CONTROLLER_PRESET_COUNT
} ControllerPreset;

/* The two controller slots of `action` under `preset`, `defaults` being the action's default slots */
typedef struct {
    int slot[BINDING_SLOTS - BINDING_PAD_SLOT];
} ControllerSlots;
ControllerSlots controller_preset_slots(ControllerPreset preset, int action, const int defaults[BINDING_SLOTS]);

#ifdef __cplusplus
}
#endif

#endif
