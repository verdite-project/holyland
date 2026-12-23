/* verdot_button.c: PC-only. See verdot_button.h. */
#include "common.h"
#include "core/game.h"
#include "input/pad.h"
#include "verdot_button.h"
#include "verdot_values.h"

#define BUTTON_HOLD 0x87F /* GameStatus.update_hold_flags while an item is picked up (MapItem_PickupAim) */

extern GameStatus game_status;
extern PadState pad_state;
extern u16 action_button, forward_button, back_button, step_left_button, step_right_button;
void Player_StopWalking(void);
const char *Quick_WhyNotInPlay(void);

static int is_held;

/* scripts_main.gd's BUTTONS; -1 none. The game's own menus take the pad's directions, and the keyboard's walking keys are others */
static int button_of(u16 pressed) {
    const u16 buttons[] = {PAD_UP | forward_button, PAD_DOWN | back_button, PAD_LEFT | step_left_button, PAD_RIGHT | step_right_button,
                           PAD_CROSS | action_button, PAD_CIRCLE | PAD_TRIANGLE};
    int i;

    for (i = 0; i < (int)(sizeof(buttons) / sizeof(buttons[0])); i++) {
        if (pressed & buttons[i]) {
            return i;
        }
    }
    return -1;
}

static const char *hold_for_button(const PortVerdotValue *args, int count, PortVerdotValue *result) {
    (void)args;
    if (count != 0) {
        return "hold_for_button takes nothing";
    }
    put_bool(result, 0);
    if (is_held || Quick_WhyNotInPlay() != NULL || game_status.update_hold_flags != 0) {
        return NULL;
    }
    is_held = 1;
    game_status.update_hold_flags = BUTTON_HOLD;
    Player_StopWalking();
    put_bool(result, 1);
    return NULL;
}

int VerdotButton_Frame(void) {
    int64_t button;

    if (!is_held) {
        return 0;
    }
    if (game_status.update_hold_flags != BUTTON_HOLD) { /* (a load, or the game's own hand: nobody waits any more) */
        is_held = 0;
        return 0;
    }
    button = button_of(pad_state.pressed);
    if (button < 0) {
        return 1;
    }
    is_held = 0;
    game_status.update_hold_flags = 0;
    port_verdot_event(PORT_VERDOT_BUTTON_PRESSED, &button, 1); /* (a menu asks for the next one in it, and the game stays held) */
    if (!is_held) {
        pad_state.pressed = 0; /* (it closed the menu, and is not the game's too) */
    }
    return 1;
}

const PortVerdotFunction verdot_button_functions[] = {
    {"hold_for_button", hold_for_button},
    {NULL, NULL},
};
