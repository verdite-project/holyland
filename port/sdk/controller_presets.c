/* Ready-made controller bindings: port/include/port/controller_presets.h */
#include <stddef.h>

#include "port/controller_presets.h"

#ifdef KF4_HAVE_SDL
#include <SDL3/SDL.h>
#define PAD(name) (BINDING_PAD | SDL_GAMEPAD_BUTTON_##name)
#define TRIGGER(name) (BINDING_TRIGGER | SDL_GAMEPAD_AXIS_##name##_TRIGGER)
#else
#define PAD(name) BINDING_NONE
#define TRIGGER(name) BINDING_NONE
#endif

/* An action a preset binds its own way; one with no line here keeps its default controller buttons */
typedef struct {
    ControllerPreset preset;
    int action;
    ControllerSlots slots;
} PresetLine;

/* SDL's places for a GameCube controller's buttons: south A, west B, east X, north Y, the right shoulder Z, the
   triggers L and R, and misc3 the click at the end of L */
static const PresetLine preset_lines[] = {
    {CONTROLLER_PRESET_GAMECUBE, ACTION_CROSS, {{PAD(SOUTH), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_CIRCLE, {{PAD(EAST), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_SQUARE, {{TRIGGER(RIGHT), PAD(WEST)}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_TRIANGLE, {{PAD(RIGHT_SHOULDER), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_SELECT, {{PAD(NORTH), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_RUN, {{TRIGGER(LEFT), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_TOGGLE_RUN, {{PAD(MISC3), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_MAP, {{PAD(DPAD_UP), BINDING_NONE}}},
    /* side steps and looking are the sticks' */
    {CONTROLLER_PRESET_GAMECUBE, ACTION_L1, {{BINDING_NONE, BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_R1, {{BINDING_NONE, BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_L2, {{BINDING_NONE, BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_R2, {{BINDING_NONE, BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_MENU_CONFIRM, {{PAD(SOUTH), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_MENU_BACK, {{PAD(WEST), PAD(EAST)}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_MENU_SQUARE, {{PAD(NORTH), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_MENU_TRIANGLE, {{PAD(RIGHT_SHOULDER), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_MENU_PREVIOUS_PAGE, {{TRIGGER(LEFT), BINDING_NONE}}},
    {CONTROLLER_PRESET_GAMECUBE, ACTION_MENU_NEXT_PAGE, {{TRIGGER(RIGHT), BINDING_NONE}}},
};

ControllerSlots controller_preset_slots(ControllerPreset preset, int action, const int defaults[BINDING_SLOTS]) {
    ControllerSlots usual = {{defaults[BINDING_PAD_SLOT], defaults[BINDING_PAD_SLOT + 1]}};

    for (size_t i = 0; i < sizeof(preset_lines) / sizeof(preset_lines[0]); i++) {
        if (preset_lines[i].preset == preset && preset_lines[i].action == action) {
            return preset_lines[i].slots;
        }
    }
    return usual;
}

int controller_preset_trigger_press(ControllerPreset preset) {
    /* (a GameCube's triggers travel far before their click: attacking and running should not need all of it) */
    return preset == CONTROLLER_PRESET_GAMECUBE ? 30 : PORT_TRIGGER_PRESS_DEFAULT;
}
