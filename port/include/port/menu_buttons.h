/* The menus' own buttons (port/sdk/menu_buttons.c): Key Bindings' "Menus" rows (ACTION_MENU_CONFIRM ... of
   port/include/port/controls.h). Each stands for a button of the PS2's, which it presses in the game's menus, and for
   what that button does in the menus the PC draws (the player menu, the full map).

   They are empty by default: the menus then use the buttons that play has, as on the PS2. Two rules once a row is
   bound, for keys and for controller buttons apart:
   - in menus, a button a row has does only that;
   - in menus, the PS2 button a row stands for is pressed by the row alone.
   In play the rows press nothing. A new row is a new entry in the table.

   Pure: the table of bindings comes in, as controls.c keeps it (a Western PS2's buttons). */
#ifndef PORT_MENU_BUTTONS_H
#define PORT_MENU_BUTTONS_H

#include <stdint.h>

#include "port/controls.h" /* PortAction, BINDING_SLOTS */

#ifdef __cplusplus
extern "C" {
#endif

/* Whether the player walks about, or a menu, a message or the title is up */
typedef enum { BUTTONS_IN_PLAY, BUTTONS_IN_MENUS } ButtonsUse;

/* The action that the binding in `slot` of `action` presses: `action` itself, the PS2 button a menu row stands for, or
   -1 when the binding does nothing there */
int menu_buttons_pressed(const int (*bindings)[BINDING_SLOTS], ButtonsUse use, int action, int slot);

/* The action whose bindings press the PS2 button `action` in menus: its row, once that has one among the two slots
   from `first_slot` (0 the keys', BINDING_PAD_SLOT the controller's), else `action` */
int menu_buttons_shown(const int (*bindings)[BINDING_SLOTS], int action, int first_slot);

/* In the menus the PC draws: the row (ACTION_MENU_...) that `binding` presses, or -1. A row with no controller button
   has its usual one there: south confirms, east goes back, west and north are the extra ones, the shoulders change
   the page. */
int menu_buttons_row(const int (*bindings)[BINDING_SLOTS], int binding);

/* The controller binding the PC's menus show for a row: its first, else its usual one */
int menu_buttons_picture(const int (*bindings)[BINDING_SLOTS], int row);

/* The controller's two buttons that together open and close the player menu, in any order: L3 + R3, or Start + Select.
   A controller with no L3 and R3 (a GameCube's) has Start + R1 too, its Z. Buttons are SDL_GamepadButton numbers, sets
   of them a bit each.
   menu_buttons_open_menu: whether pressing `button` with `held` down makes one of the pairs on a controller that has
   `buttons`. menu_buttons_open_pair: the pair to show for such a controller. */
typedef struct {
    int first, second;
} ButtonPair;
int menu_buttons_open_menu(uint32_t buttons, uint32_t held, int button);
ButtonPair menu_buttons_open_pair(uint32_t buttons);

/* A controller's Start, which is also half of the pair that opens the player menu: the game gets it when it is let go,
   for START_TAP_MS, so opening that menu does not pause the game behind it. A menu that opens forgets it (all zeros). */
#define START_TAP_MS 100u
typedef struct {
    int down;
    int tapped;
    uint32_t tapped_ms;
} StartPress;

/* (each read) Start is `down` at now_ms: whether the game sees it pressed */
int menu_buttons_start(StartPress *start, int down, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif
