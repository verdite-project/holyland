/* The menus' own buttons: port/include/port/menu_buttons.h */
#include <stddef.h>

#include "port/menu_buttons.h"

#ifdef KF4_HAVE_SDL
#include <SDL3/SDL.h>
#define PAD(name) (BINDING_PAD | SDL_GAMEPAD_BUTTON_##name)
#define BUTTON(name) SDL_GAMEPAD_BUTTON_##name
#else
#define PAD(name) BINDING_NONE
#define BUTTON(name) 0
#endif

typedef struct {
    int row;     /* ACTION_MENU_... */
    int ps2;     /* the PS2 button it stands for */
    int usual;   /* the controller's button for it in the PC's menus, while the row has none */
} MenuButton;

static const MenuButton menu_buttons[] = {
    {ACTION_MENU_CONFIRM, ACTION_CROSS, PAD(SOUTH)},
    {ACTION_MENU_BACK, ACTION_CIRCLE, PAD(EAST)},
    {ACTION_MENU_SQUARE, ACTION_SQUARE, PAD(WEST)},
    {ACTION_MENU_TRIANGLE, ACTION_TRIANGLE, PAD(NORTH)},
    {ACTION_MENU_PREVIOUS_PAGE, ACTION_L1, PAD(LEFT_SHOULDER)},
    {ACTION_MENU_NEXT_PAGE, ACTION_R1, PAD(RIGHT_SHOULDER)},
};
#define MENU_BUTTON_COUNT (sizeof(menu_buttons) / sizeof(menu_buttons[0]))

static int has(const int row[BINDING_SLOTS], int binding) {
    for (int slot = 0; slot < BINDING_SLOTS; slot++) {
        if (row[slot] == binding) {
            return 1;
        }
    }
    return 0;
}

/* The row's first binding of the two slots from first_slot, or BINDING_NONE */
static int first_of(const int row[BINDING_SLOTS], int first_slot) {
    return row[first_slot] != BINDING_NONE ? row[first_slot] : row[first_slot + 1];
}

static const MenuButton *of_row(int row) {
    for (size_t i = 0; i < MENU_BUTTON_COUNT; i++) {
        if (menu_buttons[i].row == row) {
            return &menu_buttons[i];
        }
    }
    return NULL;
}

/* The row bound to `binding`, or -1 */
static int row_with(const int (*bindings)[BINDING_SLOTS], int binding) {
    for (size_t i = 0; i < MENU_BUTTON_COUNT; i++) {
        if (has(bindings[menu_buttons[i].row], binding)) {
            return menu_buttons[i].row;
        }
    }
    return -1;
}

int menu_buttons_pressed(const int (*bindings)[BINDING_SLOTS], ButtonsUse use, int action, int slot) {
    const MenuButton *own = of_row(action);
    int binding = bindings[action][slot];
    int first_slot = slot < BINDING_PAD_SLOT ? 0 : BINDING_PAD_SLOT;

    if (binding == BINDING_NONE) {
        return -1;
    }
    if (use == BUTTONS_IN_PLAY) {
        return own == NULL ? action : -1;
    }
    if (own != NULL) {
        return own->ps2;
    }
    if (row_with(bindings, binding) >= 0 || menu_buttons_shown(bindings, action, first_slot) != action) {
        return -1;
    }
    return action;
}

int menu_buttons_shown(const int (*bindings)[BINDING_SLOTS], int action, int first_slot) {
    for (size_t i = 0; i < MENU_BUTTON_COUNT; i++) {
        const MenuButton *button = &menu_buttons[i];

        if (button->ps2 == action && first_of(bindings[button->row], first_slot) != BINDING_NONE) {
            return button->row;
        }
    }
    return action;
}

int menu_buttons_row(const int (*bindings)[BINDING_SLOTS], int binding) {
    int row;

    if (binding == BINDING_NONE) {
        return -1;
    }
    row = row_with(bindings, binding);
    for (size_t i = 0; i < MENU_BUTTON_COUNT && row < 0; i++) {
        const MenuButton *button = &menu_buttons[i];

        if (button->usual == binding && first_of(bindings[button->row], BINDING_PAD_SLOT) == BINDING_NONE) {
            row = button->row;
        }
    }
    return row;
}

int menu_buttons_picture(const int (*bindings)[BINDING_SLOTS], int row) {
    const MenuButton *button = of_row(row);
    int binding;

    if (button == NULL) {
        return BINDING_NONE;
    }
    binding = first_of(bindings[row], BINDING_PAD_SLOT);
    return binding != BINDING_NONE ? binding : button->usual;
}

static uint32_t bit(int button) {
    return button >= 0 && button < 32 ? (uint32_t)1 << button : 0;
}

#define STICKS (bit(BUTTON(LEFT_STICK)) | bit(BUTTON(RIGHT_STICK)))

/* Pressing `button` leaves both of the pair down */
static int makes(ButtonPair pair, uint32_t held, int button) {
    const uint32_t both = bit(pair.first) | bit(pair.second);

    return (both & bit(button)) != 0 && ((held | bit(button)) & both) == both;
}

int menu_buttons_open_menu(uint32_t buttons, uint32_t held, int button) {
    const ButtonPair select = {BUTTON(START), BUTTON(BACK)};

    return makes(select, held, button) || makes(menu_buttons_open_pair(buttons), held, button);
}

ButtonPair menu_buttons_open_pair(uint32_t buttons) {
    const ButtonPair sticks = {BUTTON(LEFT_STICK), BUTTON(RIGHT_STICK)}, z = {BUTTON(START), BUTTON(RIGHT_SHOULDER)};

    return (buttons & STICKS) == STICKS ? sticks : z;
}

int menu_buttons_start(StartPress *start, int down, uint32_t now_ms) {
    if (start->down && !down) {
        start->tapped = 1;
        start->tapped_ms = now_ms;
    }
    start->down = down;
    start->tapped = start->tapped && now_ms - start->tapped_ms < START_TAP_MS;
    return start->tapped;
}
