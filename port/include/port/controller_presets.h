/* Ready-made controller bindings (port/sdk/controller_presets.c), chosen on Key Bindings: a preset fills the
   controller's two slots of every action, on any controller, and each stays the player's to change after. Keys and mouse
   buttons are left alone, and nothing chooses a preset but the player.

       Default    the PS2's layout, the port's default bindings
       GameCube   for a controller with one shoulder button, no Select and no sticks to press:
                  R or B attack, Z magic, A use, L run (held; pressed to its click, until the player stops), Y the
                  shortcut, X the game's menu, d-pad up the map; in menus A confirms, B goes back and so does X,
                  which opened them, Y and Z are Square and Triangle, L and R change the page

   GameCube expects the C-stick to look and side steps on the control stick: the player menu turns twin-stick on with
   it. A new preset is an id and its lines in the table. */
#ifndef PORT_CONTROLLER_PRESETS_H
#define PORT_CONTROLLER_PRESETS_H

#include "port/controls.h" /* BINDING_SLOTS */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { CONTROLLER_PRESET_DEFAULT, CONTROLLER_PRESET_GAMECUBE, CONTROLLER_PRESET_COUNT } ControllerPreset;

/* The two controller slots of `action` under `preset`, `defaults` being the action's default slots */
typedef struct {
    int slot[BINDING_SLOTS - BINDING_PAD_SLOT];
} ControllerSlots;
ControllerSlots controller_preset_slots(ControllerPreset preset, int action, const int defaults[BINDING_SLOTS]);

/* How far a trigger is pulled before it presses under `preset`, in percent (port_controls_set_trigger_press) */
int controller_preset_trigger_press(ControllerPreset preset);

#ifdef __cplusplus
}
#endif

#endif
