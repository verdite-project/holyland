/* PC controls (port/include/port/controls.h): the keyboard, the mouse and a game controller as the pad, all at
   once, through one binding table the settings overlay rebinds and settings.json keeps. There is no layout to
   choose: what each does follows what the player is doing.

   The keyboard (the game's own button for each in brackets):
       W A S D       walk and step sideways (the game's own walking buttons, eased as the d-pad's, whatever
                     twin-stick is: port/include/port/walk_keys.h), move the menus' cursor
       arrows        the d-pad: walk and turn, move the menus' cursor
       I J K L       the right stick: turn and look
       Space         square (attack)                 F          cross (use, talk, confirm)
       Q             triangle (magic)                Escape, Tab  circle (the menu, back)
       Z / C         L1 / R1 (side steps, a menu's pages)
       Page Down / Up  L2 / R2 (look down / up)      Enter      start (pause)
       Backspace     select (the shortcut)           Left Shift  run (held)
   The mouse, held while the player is in control (the window focused, no menu over the game): moving turns and
   looks; left square, right triangle, middle cross, the side buttons L1 / R1. Out of play (menus, pause,
   dialogue) left is cross, right circle, middle cross (the menu mouse), and the wheel up / down (in play it does
   what it is bound to, nothing by default). On a menu
   screen that takes pointing (port/include/port/menu_pointer.h) the mouse is let go: the pointer moves the
   cursor to the line under it and the left button chooses the line clicked; a click on nothing does nothing.
   Elsewhere out of play (a message, a cutscene) the mouse stays held and the cursor hidden. A menu over the
   game (the player menu, the full map) or another window lets it go; a click in play takes it back.

   While the mouse is let go its cursor hides after a short idle period. Mouse input brings it back.

   A controller's buttons are the PS2 pad's (A cross, B circle, X square, Y triangle, the shoulders and triggers
   L1 R1 L2 R2); with Japanese buttons A and B change places. F2 / F4 take and load a quick save (port/platform/quicksave.c), F5 / F7 save and load the quick
   slot's save state, and F3 shows or hides the frame-rate counter.

   On the keyboard running is Run's (Left Shift, held), and the action key (F) only uses things. A controller's
   action button (cross) runs and uses, as on the PS2; Run can be given a button of its own too. Twin-stick controls (port/include/port/twin_stick.h, on by default) make a
   controller's left stick walk and step sideways and the right stick turn and look; off, the left stick is the
   d-pad (walk and turn), as on the PS2. It changes only the controller's sticks: W A S D are the same either way
   (port/include/port/walk_keys.h).

   Mouse look turns the player in Player_Move, where the game adds the pad's turning (port_mouse_look): each
   movement is applied once, so it neither coasts nor builds speed. A mouse button held as play starts or stops
   does nothing until it is let go (a menu's click does not become an attack). A pad script (--input) turns all of this off, so scripted runs stay the same. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/automap.h"
#include "port/controls.h"
#include "port/controller_layouts.h"
#include "port/controller_presets.h"
#include "port/own_text.h" /* OWN_WORD */
#include "port/debug.h"
#include "port/host.h"
#include "port/menu_buttons.h"
#include "port/menu_pointer.h"
#include "port/mouse_lead.h"
#include "port/cinematic.h"
#include "port/overlay.h"
#include "port/player_ui.h"
#include "port/platform.h"
#include "port/run_pull.h"
#include "port/present_vk.h"
#include "port/savestate.h"
#include "port/quicksave.h"
#include "port/settings.h"
#include "port/stats.h"
#include "port/hands.h"
#include "port/walk_keys.h"
#include "port/wheel_presses.h"
#include "port/wii_remote.h"

#ifdef KF4_HAVE_SDL
#include <SDL3/SDL.h>
#endif

#define PI 3.14159265358979323846
#define RADIANS_PER_PIXEL (0.15 * PI / 180.0)
#define MAX_TURN (PI / 2.0)

_Static_assert(ACTION_HELD_COUNT <= 64, "held actions must fit in a uint64_t");

static struct {
    int captured;                /* the mouse is held (SDL's relative mouse mode) */
    int wants_capture;           /* the player has not let it go (ACTION_CAPTURE_MOUSE) */
    uint64_t mouse_activity;     /* SDL_GetTicks at the last mouse input */
    int mouse_turning;           /* the mouse turned the view since a controller was last used (port_mouse_turning) */
    PortDevice device;           /* used last (port_controls_device) */
    int device_used;             /* a key, the mouse or a controller has been used: a controller plugged in no longer
                                    changes it */
    uint64_t motion_after;       /* SDL_GetTicks before which mouse motion is not the player's (SDL's warp) */
    uint32_t gameplay_ms;        /* SDL_GetTicks at the last read in play */
    int focused;
    int blocked;                 /* the overlay is open */
    int unblocked;               /* it has just closed: what is held is ignored until let go */
    double yaw;                  /* mouse movement not yet applied, in radians */
    double pitch;
    uint64_t look_vblank;        /* the vblank of the game's last call, and what it said */
    int reads_since_look;        /* the game's reads of the pad since that call (port_controls_game_read_pad) */
    int look_gameplay;
    int seen_look;
    int previous_gameplay;
    ButtonsUse previous_use;     /* what the buttons did at the last read (buttons_use) */
    unsigned int previous_buttons;
    unsigned int swallowed;      /* mouse buttons held across a change of mode, ignored until released */
    uint64_t previous_actions;
    uint64_t swallowed_actions;  /* actions held when the overlay closed */
    int wheel;                   /* the wheel's notches since the last read, up positive */
    WheelPresses wheel_presses;  /* those turned in play, for what is bound to the wheel */
    uint32_t tap_until[16];      /* a short press is held this long, so the game's frame sees it */
    uint32_t wheel_until[2];
    int run;                     /* Run held or toggled */
    int run_percent;             /* how much of the run it asks for (port/include/port/run_pull.h) */
    WalkToggles toggles;
    StartPress start;            /* the controller's Start */
    unsigned int pad_buttons;    /* libpad's buttons held on the controller, at the last read */
    unsigned int action_bit;     /* the game's action button, as its last Player_Update said (cross until then) */
    int listen_action;           /* rebinding: the slot waiting for a press (-1: none) */
    int listen_slot;
    int triggers_down;   /* a bit for each of the two, as the last events had them */
    int trigger_pressed; /* the trigger's binding the last event pressed, or BINDING_NONE */
    uint32_t listen_until;
    int listen_pulled;   /* a trigger pulled while a slot waits, which may still be pressed to its click */
} pc;

/* ---- The actions ------------------------------------------------------------------------------ */
static const struct {
    const char *id;
    const char *label;
    unsigned int bit; /* libpad's button (0: a stick or the PC's own) */
} actions[ACTION_COUNT] = {
    [ACTION_UP] = {"up", OWN_WORD("D-pad up"), 0x0010},
    [ACTION_DOWN] = {"down", OWN_WORD("D-pad down"), 0x0040},
    [ACTION_LEFT] = {"left", OWN_WORD("D-pad left"), 0x0080},
    [ACTION_RIGHT] = {"right", OWN_WORD("D-pad right"), 0x0020},
    [ACTION_CROSS] = {"cross", OWN_WORD("Cross"), 0x4000},
    [ACTION_CIRCLE] = {"circle", OWN_WORD("Circle"), 0x2000},
    [ACTION_SQUARE] = {"square", OWN_WORD("Square"), 0x8000},
    [ACTION_TRIANGLE] = {"triangle", OWN_WORD("Triangle"), 0x1000},
    [ACTION_L1] = {"l1", OWN_WORD("L1"), 0x0400},
    [ACTION_R1] = {"r1", OWN_WORD("R1"), 0x0800},
    [ACTION_L2] = {"l2", OWN_WORD("L2"), 0x0100},
    [ACTION_R2] = {"r2", OWN_WORD("R2"), 0x0200},
    [ACTION_L3] = {"l3", OWN_WORD("L3 (left stick press)"), 0x0002},
    [ACTION_R3] = {"r3", OWN_WORD("R3 (right stick press)"), 0x0004},
    [ACTION_START] = {"start", OWN_WORD("Start"), 0x0008},
    [ACTION_SELECT] = {"select", OWN_WORD("Select"), 0x0001},
    [ACTION_LEFT_STICK_UP] = {"left_stick_up", OWN_WORD("Walk forward"), 0},
    [ACTION_LEFT_STICK_DOWN] = {"left_stick_down", OWN_WORD("Walk back"), 0},
    [ACTION_LEFT_STICK_LEFT] = {"left_stick_left", OWN_WORD("Step left"), 0},
    [ACTION_LEFT_STICK_RIGHT] = {"left_stick_right", OWN_WORD("Step right"), 0},
    [ACTION_RIGHT_STICK_UP] = {"right_stick_up", OWN_WORD("Right stick up"), 0},
    [ACTION_RIGHT_STICK_DOWN] = {"right_stick_down", OWN_WORD("Right stick down"), 0},
    [ACTION_RIGHT_STICK_LEFT] = {"right_stick_left", OWN_WORD("Right stick left"), 0},
    [ACTION_RIGHT_STICK_RIGHT] = {"right_stick_right", OWN_WORD("Right stick right"), 0},
    [ACTION_RUN] = {"run", OWN_WORD("Run (hold)"), 0},
    [ACTION_TOGGLE_RUN] = {"toggle_run", OWN_WORD("Run (toggle)"), 0},
    [ACTION_AUTO_WALK] = {"auto_walk", OWN_WORD("Walk forward (toggle)"), 0},
    [ACTION_CAPTURE_MOUSE] = {"capture_mouse", OWN_WORD("Release / take back the mouse"), 0},
    [ACTION_QUICK_SAVE] = {"quick_save", OWN_WORD("Save state (debugging, same build)"), 0},
    [ACTION_QUICK_LOAD] = {"quick_load", OWN_WORD("Load state (debugging, same build)"), 0},
    [ACTION_GAME_SAVE] = {"game_quick_save", OWN_WORD("Quick save"), 0},
    [ACTION_GAME_LOAD] = {"game_quick_load", OWN_WORD("Quick load"), 0},
    [ACTION_GS_CAPTURE] = {"gs_capture", OWN_WORD("GS frame capture (debug)"), 0},
    [ACTION_STATE_DUMP] = {"state_dump", OWN_WORD("Game state dump (debug)"), 0},
    [ACTION_AUDIO_TAIL] = {"audio_tail", OWN_WORD("Last 20 s of sound (debug)"), 0},
    [ACTION_FLASH_RECORD] = {"flash_record", OWN_WORD("Flash recorder: the last pictures (debug)"), 0},
    [ACTION_SHOW_FPS] = {"show_fps", OWN_WORD("Show / hide the frame rate"), 0},
    [ACTION_STATS_PANEL] = {"stats_panel", OWN_WORD("Show / hide the stats panel (mod)"), 0},
    [ACTION_MAP] = {"map", OWN_WORD("Map (the automap mod)"), 0},
    [ACTION_MINIMAP] = {"minimap", OWN_WORD("Show / hide the minimap"), 0},
    [ACTION_PLAYER_MENU] = {"player_menu", OWN_WORD("Open / close this menu"), 0},
    [ACTION_WEAPON_SWAP] = {"weapon_swap", OWN_WORD("Swap weapon (hands mod)"), 0},
    [ACTION_SPELL_SWAP] = {"spell_swap", OWN_WORD("Swap spell (hands mod)"), 0},
    [ACTION_HOTKEY_NEXT] = {"hotkey_next", OWN_WORD("Next hotkey (hands mod)"), 0},
    [ACTION_HOTKEY_PREVIOUS] = {"hotkey_previous", OWN_WORD("Previous hotkey (hands mod)"), 0},
    [ACTION_CINEMATIC_CAMERA] = {"cinematic_camera", OWN_WORD("Cinematic camera: fly / land (cheat)"), 0},
    [ACTION_FLY_UP] = {"fly_up", OWN_WORD("Cinematic camera: fly up"), 0},
    [ACTION_FLY_DOWN] = {"fly_down", OWN_WORD("Cinematic camera: fly down"), 0},
    [ACTION_MENU_CONFIRM] = {"menu_confirm", OWN_WORD("Menu: confirm"), 0},
    [ACTION_MENU_BACK] = {"menu_back", OWN_WORD("Menu: back"), 0},
    [ACTION_MENU_SQUARE] = {"menu_square", OWN_WORD("Menu: Square's action"), 0},
    [ACTION_MENU_TRIANGLE] = {"menu_triangle", OWN_WORD("Menu: Triangle's action"), 0},
    [ACTION_MENU_PREVIOUS_PAGE] = {"menu_previous_page", OWN_WORD("Menu: previous page"), 0},
    [ACTION_MENU_NEXT_PAGE] = {"menu_next_page", OWN_WORD("Menu: next page"), 0},
};

/* The hands mod's key of the action, -1 none */
static int hands_key_of(int action) {
    switch (action) {
    case ACTION_WEAPON_SWAP:
        return HANDS_KEY_WEAPON;
    case ACTION_SPELL_SWAP:
        return HANDS_KEY_SPELL;
    case ACTION_HOTKEY_NEXT:
        return HANDS_KEY_HOTKEY_NEXT;
    case ACTION_HOTKEY_PREVIOUS:
        return HANDS_KEY_HOTKEY_PREVIOUS;
    default:
        return -1;
    }
}

/* The mods' keys (ACTION_MOD_FIRST ...): named at start from the mods' mod.json (port/platform/mods.c) */
static char mod_ids[ACTION_MOD_LAST - ACTION_MOD_FIRST + 1][128];
static char mod_labels[ACTION_MOD_LAST - ACTION_MOD_FIRST + 1][128];
static int mod_used[ACTION_MOD_LAST - ACTION_MOD_FIRST + 1];
static volatile int mod_presses[ACTION_MOD_LAST - ACTION_MOD_FIRST + 1];
static volatile int mod_held[ACTION_MOD_LAST - ACTION_MOD_FIRST + 1];

static int is_mod_action(int action) {
    return action >= ACTION_MOD_FIRST && action <= ACTION_MOD_LAST;
}

const char *port_controls_action_label(int action) {
    if (is_mod_action(action)) {
        return mod_labels[action - ACTION_MOD_FIRST]; /* (a stable buffer: the menu keeps the pointer) */
    }
    return action >= 0 && action < ACTION_COUNT ? actions[action].label : "?";
}

const char *port_controls_action_id(int action) {
    if (is_mod_action(action)) {
        return mod_ids[action - ACTION_MOD_FIRST][0] ? mod_ids[action - ACTION_MOD_FIRST] : "mod.unused";
    }
    return action >= 0 && action < ACTION_COUNT ? actions[action].id : "?";
}

void port_controls_mod_action_used(int action, int used) {
    if (is_mod_action(action)) {
        mod_used[action - ACTION_MOD_FIRST] = used;
    }
}

int port_controls_mod_presses(int action) {
    int presses;

    if (!is_mod_action(action)) {
        return 0;
    }
    presses = mod_presses[action - ACTION_MOD_FIRST];
    mod_presses[action - ACTION_MOD_FIRST] = 0;
    return presses;
}

int port_controls_mod_held(int action) {
    return is_mod_action(action) && mod_held[action - ACTION_MOD_FIRST];
}

int port_controls_action_used(int action) {
    if (is_mod_action(action)) {
        return mod_used[action - ACTION_MOD_FIRST];
    }
    if (action == ACTION_STATS_PANEL) {
        return port_stats_options.on;
    }
    if (action == ACTION_MAP || action == ACTION_MINIMAP) {
        return port_automap.enabled;
    }
    if (hands_key_of(action) >= 0) {
        return port_hands.enabled;
    }
    if (action == ACTION_CINEMATIC_CAMERA || action == ACTION_FLY_UP || action == ACTION_FLY_DOWN) {
        return port_cinematic_enabled();
    }
    return action >= 0 && action < ACTION_COUNT;
}

/* ---- The table ------------------------------------------------------------------------------- */
#ifdef KF4_HAVE_SDL
#define KEY(name) (BINDING_KEY | SDL_SCANCODE_##name)
#define MOUSE(n) (BINDING_MOUSE | (n))
#define PAD(name) (BINDING_PAD | SDL_GAMEPAD_BUTTON_##name)
#define TRIGGER(name) (BINDING_TRIGGER | SDL_GAMEPAD_AXIS_##name##_TRIGGER)
#else
#define KEY(name) 0
#define MOUSE(n) 0
#define PAD(name) 0
#define TRIGGER(name) 0
#endif

/* Two keys or mouse buttons and two controller buttons an action. The game's buttons: square attacks, triangle
   casts, cross uses (and on a controller runs), circle opens the menu, select the shortcut, start
   pauses (Input_SetDefaultControls). In the menus cross chooses, circle goes back, and square and triangle do
   a screen's own things (triangle takes off what is worn). */
static int default_bindings[ACTION_COUNT][BINDING_SLOTS] = { /* (the mods' keys' given at start) */
    [ACTION_UP] = {KEY(UP), 0, PAD(DPAD_UP)},
    [ACTION_DOWN] = {KEY(DOWN), 0, PAD(DPAD_DOWN)},
    [ACTION_LEFT] = {KEY(LEFT), 0, PAD(DPAD_LEFT)},
    [ACTION_RIGHT] = {KEY(RIGHT), 0, PAD(DPAD_RIGHT)},
    [ACTION_CROSS] = {KEY(F), MOUSE(2), PAD(SOUTH)},
    [ACTION_CIRCLE] = {KEY(ESCAPE), KEY(TAB), PAD(EAST)},
    [ACTION_SQUARE] = {KEY(SPACE), MOUSE(1), PAD(WEST)},
    [ACTION_TRIANGLE] = {KEY(Q), MOUSE(3), PAD(NORTH)},
    [ACTION_L1] = {KEY(Z), MOUSE(4), PAD(LEFT_SHOULDER)},
    [ACTION_R1] = {KEY(C), MOUSE(5), PAD(RIGHT_SHOULDER)},
    [ACTION_L2] = {KEY(PAGEDOWN), 0, TRIGGER(LEFT)},
    [ACTION_R2] = {KEY(PAGEUP), 0, TRIGGER(RIGHT)},
    [ACTION_L3] = {0, 0, PAD(LEFT_STICK)},
    [ACTION_R3] = {0, 0, PAD(RIGHT_STICK)},
    [ACTION_START] = {KEY(RETURN), 0, PAD(START)},
    [ACTION_SELECT] = {KEY(BACKSPACE), 0, PAD(BACK)},
    [ACTION_RUN] = {KEY(LSHIFT)},
    [ACTION_LEFT_STICK_UP] = {KEY(W)},
    [ACTION_LEFT_STICK_DOWN] = {KEY(S)},
    [ACTION_LEFT_STICK_LEFT] = {KEY(A)},
    [ACTION_LEFT_STICK_RIGHT] = {KEY(D)},
    [ACTION_RIGHT_STICK_UP] = {KEY(I)},
    [ACTION_RIGHT_STICK_DOWN] = {KEY(K)},
    [ACTION_RIGHT_STICK_LEFT] = {KEY(J)},
    [ACTION_RIGHT_STICK_RIGHT] = {KEY(L)},
    [ACTION_QUICK_SAVE] = {KEY(F5)},
    [ACTION_QUICK_LOAD] = {KEY(F7)},
    [ACTION_GAME_SAVE] = {KEY(F2)},
    [ACTION_GAME_LOAD] = {KEY(F4)},
    [ACTION_GS_CAPTURE] = {KEY(F9)},
    [ACTION_STATE_DUMP] = {KEY(F10)},
    [ACTION_AUDIO_TAIL] = {KEY(F12)},
    [ACTION_FLASH_RECORD] = {KEY(F8)},
    [ACTION_SHOW_FPS] = {KEY(F3)},
    [ACTION_STATS_PANEL] = {KEY(F6)},
    [ACTION_MAP] = {KEY(M)},
    [ACTION_MINIMAP] = {KEY(N)},
    [ACTION_PLAYER_MENU] = {0, 0, PAD(TOUCHPAD)},
    [ACTION_WEAPON_SWAP] = {KEY(1), KEY(R), PAD(DPAD_RIGHT)},
    [ACTION_SPELL_SWAP] = {KEY(2), KEY(T), PAD(DPAD_LEFT)},
    [ACTION_HOTKEY_NEXT] = {KEY(3), KEY(G), PAD(DPAD_DOWN)},
    [ACTION_HOTKEY_PREVIOUS] = {KEY(4), 0, PAD(DPAD_UP)},
    [ACTION_CINEMATIC_CAMERA] = {KEY(V), 0, PAD(MISC1)},
    [ACTION_FLY_UP] = {KEY(X)},
    [ACTION_FLY_DOWN] = {KEY(LCTRL)},
};
/* The mouse outside play: left cross, right circle, middle cross */
static const int default_menu_mouse[3] = {ACTION_CROSS, ACTION_CIRCLE, ACTION_CROSS};

/* The table in use: the defaults until settings.json (port/overlay/settings.c) or the overlay changes it, which
   may be before port_controls_init */
static int tables_ready;
static int bindings[ACTION_COUNT][BINDING_SLOTS];
static int menu_mouse[3];
static double sensitivity;
static int invert_y;
static int mouse_lead = 0; /* instant mouse look (port/include/port/mouse_lead.h) */
static ControllerLayout layout = CONTROLLER_LAYOUT_ORIGINAL; /* in play (port/include/port/controller_layouts.h) */
static int japanese_buttons;
static int trigger_press_percent = PORT_TRIGGER_PRESS_DEFAULT;

static void reset_tables(void) {
    memcpy(bindings, default_bindings, sizeof(bindings));
    memcpy(menu_mouse, default_menu_mouse, sizeof(menu_mouse));
    sensitivity = 1.0;
    invert_y = 0;
}

static void tables_init(void) {
    if (tables_ready) {
        return;
    }
    reset_tables();
    tables_ready = 1;
}

void port_controls_reset(void) {
    tables_init();
    reset_tables();
    port_gs_glyph_keys_changed();
}

void port_controls_apply_preset(int preset) {
    if (preset < 0 || preset >= CONTROLLER_PRESET_COUNT) {
        return;
    }
    tables_init();
    for (int action = 0; action < ACTION_COUNT; action++) {
        ControllerSlots slots = controller_preset_slots((ControllerPreset)preset, action, default_bindings[action]);

        if (!is_mod_action(action)) {
            memcpy(&bindings[action][BINDING_PAD_SLOT], slots.slot, sizeof(slots.slot));
        }
    }
    port_controls_set_trigger_press(PORT_TRIGGER_PRESS_DEFAULT);
    port_gs_glyph_keys_changed();
}

static int preset_in_use(ControllerPreset preset) {
    for (int action = 0; action < ACTION_COUNT; action++) {
        ControllerSlots slots = controller_preset_slots(preset, action, default_bindings[action]);

        if (!is_mod_action(action) && memcmp(&bindings[action][BINDING_PAD_SLOT], slots.slot, sizeof(slots.slot)) != 0) {
            return 0;
        }
    }
    return 1;
}

int port_controls_preset(void) {
    tables_init();
    for (int preset = 0; preset < CONTROLLER_PRESET_COUNT; preset++) {
        if (preset_in_use((ControllerPreset)preset)) {
            return preset;
        }
    }
    return -1;
}

int port_controls_menu_row_button(int row) {
    tables_init();
    return port_controls_on_controller(menu_buttons_picture(bindings, row));
}

int port_controls_menu_keys_of(int action) {
    tables_init();
    return menu_buttons_shown(bindings, action, 0);
}

int port_controls_binding(int action, int slot) {
    if (action < 0 || action >= ACTION_COUNT || slot < 0 || slot >= BINDING_SLOTS) {
        return BINDING_NONE;
    }
    tables_init();
    return bindings[action][slot];
}

void port_controls_bind(int action, int slot, int binding) {
    if (action < 0 || action >= ACTION_COUNT || slot < 0 || slot >= BINDING_SLOTS) {
        return;
    }
    tables_init();
    bindings[action][slot] = binding;
    port_gs_glyph_keys_changed();
}

void port_controls_mod_action(int action, const char *id, const char *label, const char *binding) {
    int code = BINDING_NONE, i = action - ACTION_MOD_FIRST;

    if (!is_mod_action(action)) {
        return;
    }
    snprintf(mod_ids[i], sizeof(mod_ids[i]), "%s", id);
    snprintf(mod_labels[i], sizeof(mod_labels[i]), "%s", label);
    if (binding != NULL && !port_controls_binding_parse(binding, &code)) {
        code = BINDING_NONE;
    }
    default_bindings[action][0] = code;
    default_bindings[action][1] = BINDING_NONE;
    default_bindings[action][2] = BINDING_NONE;
    default_bindings[action][3] = BINDING_NONE;
    if (tables_ready) {
        memcpy(bindings[action], default_bindings[action], sizeof(bindings[action]));
    }
}

int port_controls_is_default(int action) {
    tables_init();
    return memcmp(bindings[action], default_bindings[action], sizeof(bindings[action])) == 0;
}

void port_controls_give_way(int action) {
    if (port_controls_is_default(action)) {
        bindings_give_way(bindings, ACTION_COUNT, action);
        port_gs_glyph_keys_changed();
    }
}

int port_controls_menu_mouse(int button) {
    tables_init();
    return button >= 0 && button < 3 ? menu_mouse[button] : -1;
}

void port_controls_set_menu_mouse(int button, int action) {
    tables_init();
    if (button >= 0 && button < 3) {
        menu_mouse[button] = action;
    }
}

double port_controls_mouse_sensitivity(void) {
    tables_init();
    return sensitivity;
}

int port_controls_mouse_invert(void) {
    tables_init();
    return invert_y;
}

void port_controls_set_mouse(double new_sensitivity, int new_invert_y) {
    tables_init();
    sensitivity = new_sensitivity < 0.05 ? 0.05 : new_sensitivity > 10.0 ? 10.0 : new_sensitivity;
    invert_y = new_invert_y != 0;
}

int port_controls_mouse_lead(void) {
    return mouse_lead;
}

void port_controls_set_mouse_lead(int on) {
    mouse_lead = on != 0;
}

int port_controls_layout(void) {
    return (int)layout;
}

void port_controls_set_layout(int new_layout) {
    layout = new_layout >= 0 && new_layout < CONTROLLER_LAYOUT_COUNT ? (ControllerLayout)new_layout
                                                                      : CONTROLLER_LAYOUT_ORIGINAL;
}

int port_controls_japanese_buttons(void) {
    return japanese_buttons;
}

void port_controls_set_japanese_buttons(int on) {
    japanese_buttons = on != 0;
    port_gs_glyph_keys_changed();
}

int port_controls_on_controller(int binding) {
    return japanese_buttons ? controller_buttons_swapped(binding) : binding;
}

int port_controls_trigger_press(void) {
    return trigger_press_percent;
}

void port_controls_set_trigger_press(int percent) {
    trigger_press_percent = percent < PORT_TRIGGER_PRESS_MIN   ? PORT_TRIGGER_PRESS_MIN
                            : percent > PORT_TRIGGER_PRESS_MAX ? PORT_TRIGGER_PRESS_MAX
                                                               : percent;
}

/* How far a trigger is pulled before it is down, in SDL's units (0 at rest, 32767 pulled all the way) */
static int trigger_down(void) {
    return trigger_press_percent * 32767 / 100;
}

/* Instant mouse look now: held off while the cinematic camera flies, whose look smoothing and the lead together
   judder (Verdite3 aeb5030); the setting is left as it is */
static int lead_on(void) {
    return mouse_lead && !port_cinematic_flying();
}

/* The mouse motion not yet spent, as the next port_mouse_look will give it, to instant mouse look (nothing
   while it is off: then nothing is spent there either, and no picture is turned) */
static double held_turn(double turn) {
    return turn < -MAX_TURN ? -MAX_TURN : turn > MAX_TURN ? MAX_TURN : turn;
}

/* A reading's time in vblanks: now, as the pictures' tags reckon it (the vblank's number before its times are known) */
static double reading_time(void) {
    double at = port_video_vblanks_at(port_wall_seconds());

    return at >= 0 ? at : (double)port_vblank_count();
}

static void lead_waiting(void) {
    MouseTurn waiting = {0, 0};

    if (lead_on()) {
        waiting.yaw_rad = held_turn(pc.yaw);
        waiting.pitch_rad = held_turn(pc.pitch);
    }
    port_mouse_lead_waiting(waiting, reading_time());
}

/* KF4_DIAG_SPIN=RAD_S (developers): a steady turn of RAD_S radians a second added in play as the mouse's motion
   would be, also with a pad script (--input), to test a fast spin of the mouse without one (the
   pictures between's cuts, the world at the screen's edge: port/include/port/interp_camera.h, past_band.h). 0: off */
static double diag_spin_rad_s(void) {
    static int read;
    static double rad_s;

    if (!read) {
        const char *e = getenv("KF4_DIAG_SPIN");

        rad_s = e != NULL ? atof(e) : 0.0;
        read = 1;
    }
    return rad_s;
}

/* (KF4_DIAG_SPIN) the spin's turn since the last call added to what is waiting, by the time the readings go by
   (reading_time: as a mouse read then would have moved); 1 when it is on */
static int diag_spin_add(void) {
    static double last_v = -1;
    double rad_s = diag_spin_rad_s(), now_v;

    if (rad_s == 0.0) {
        return 0;
    }
    now_v = reading_time();
    if (last_v >= 0 && now_v > last_v && now_v - last_v < 8) {
        pc.yaw += rad_s * (now_v - last_v) * (1001.0 / 60000.0);
    }
    last_v = now_v;
    return 1;
}

static void set_captured(int captured);

void port_controls_init(void) {
    memset(&pc, 0, sizeof(pc));
    pc.action_bit = 0x4000; /* (cross: Input_SetDefaultControls's action button) */
    pc.focused = 1;
    pc.wants_capture = 1;
#ifdef KF4_HAVE_SDL
    pc.mouse_activity = SDL_GetTicks();
#endif
    pc.listen_action = -1;
    tables_init();
}

/* The player was in control at the game's last frame */
static int in_gameplay(void) {
    return pc.seen_look && pc.look_gameplay && port_vblank_count() - pc.look_vblank <= 2;
}

/* The player is walking about, however long the game's frames take: each reads the pad once and then moves the
   player. A menu or a message reads the pad and moves nobody, so its second read says play has stopped. */
static int in_play_at_any_speed(void) {
    return pc.seen_look && pc.look_gameplay && pc.reads_since_look <= 1;
}

void port_controls_game_read_pad(void) {
    if (pc.reads_since_look < 2) {
        pc.reads_since_look++;
    }
}

int port_mouse_look(int gameplay, float *yaw, float *pitch) {
    double y;
    double p;

    *yaw = *pitch = 0.0f;
    if (port_options.input != NULL) {
        /* a recording made with mouse look: its turns, call for call */
        int turned = port_pad_replay_look(yaw, pitch);

        if (turned >= 0) {
            MouseTurn none = {0, 0};

            /* (no instant mouse look: its readings go by the wall clock, and the pictures between would not
               repeat) */
            port_mouse_lead_waiting(none, reading_time());
            if (turned) {
                pc.mouse_turning = 1;
            }
            return turned;
        }
    }
    if (port_options.input != NULL && diag_spin_rad_s() == 0.0) {
        MouseTurn none = {0, 0};

        port_mouse_lead_waiting(none, reading_time()); /* (no mouse look: nothing ahead) */
        return 0;
    }
    pc.seen_look = 1;
    pc.look_vblank = port_vblank_count();
    pc.reads_since_look = 0;
    pc.look_gameplay = gameplay;
    if (!gameplay || (!pc.captured && diag_spin_rad_s() == 0.0)) {
        pc.yaw = pc.pitch = 0.0;
        lead_waiting();
        return 0;
    }
    diag_spin_add();
    y = held_turn(pc.yaw);
    p = held_turn(pc.pitch);
    pc.yaw = pc.pitch = 0.0;
    if (y == 0.0 && p == 0.0) {
        return 0;
    }
    if (lead_on()) {
        MouseTurn spent = {y, p};

        port_mouse_lead_spent(spent); /* (out of what waited: the hand is where it was) */
    } else {
        lead_waiting();
    }
    *yaw = (float)y;
    *pitch = (float)p;
    port_pad_record_look(*yaw, *pitch); /* (--record-input) */
    pc.mouse_turning = 1;
    return 1;
}

int port_mouse_turning(void) {
    return pc.mouse_turning;
}

/* Whether the player runs: Run held, or the controller's action button held; -1 under a pad
   script (what it held stands) */
int port_controls_run_state(void) {
    if (port_options.input != NULL) {
        return -1;
    }
    return pc.run || (pc.pad_buttons & pc.action_bit) != 0;
}

int port_controls_run_percent(void) {
    if (port_options.input != NULL) {
        const int pull = port_pad_script_pull();

        return pull < 0 ? RUN_PULL_FULL : pull;
    }
    return !pc.run || (pc.pad_buttons & pc.action_bit) != 0 ? RUN_PULL_FULL : pc.run_percent;
}

float port_controls_run_speed(float full) {
    return run_pull_speed(port_controls_run_percent(), full);
}

int port_controls_run_drain(int full) {
    return run_pull_drain(port_controls_run_percent(), full);
}

/* Running is Run's or the controller's action button's; under a pad script, what its recording says (run=) */
unsigned int port_controls_run_held(unsigned int held, unsigned int action_bit) {
    int run;

    pc.action_bit = action_bit;
    run = port_options.input != NULL ? port_pad_script_run() : port_controls_run_state();

    if (run < 0) {
        return held;
    }
    return run ? held | action_bit : held & ~action_bit;
}

PortPadButton port_controls_pad_button(int action) {
#ifdef KF4_HAVE_SDL
    static const struct {
        int binding;
        PortPadButton button;
    } shown[] = {
        {PAD(SOUTH), PORT_PAD_SOUTH},
        {PAD(EAST), PORT_PAD_EAST},
        {PAD(WEST), PORT_PAD_WEST},
        {PAD(NORTH), PORT_PAD_NORTH},
        {PAD(LEFT_SHOULDER), PORT_PAD_LEFT_SHOULDER},
        {PAD(RIGHT_SHOULDER), PORT_PAD_RIGHT_SHOULDER},
        {TRIGGER(LEFT), PORT_PAD_LEFT_TRIGGER},
        {TRIGGER(RIGHT), PORT_PAD_RIGHT_TRIGGER},
        {PAD(MISC3), PORT_PAD_LEFT_TRIGGER}, /* (a GameCube's trigger clicks) */
        {PAD(MISC4), PORT_PAD_RIGHT_TRIGGER},
    };
    int binding = BINDING_NONE;
    int slot;

    tables_init();
    action = menu_buttons_shown(bindings, action, BINDING_PAD_SLOT);
    for (slot = BINDING_PAD_SLOT; slot < BINDING_SLOTS; slot++) {
        int at = port_controls_binding(action, slot);

        if (BINDING_KIND(at) == BINDING_PAD || BINDING_KIND(at) == BINDING_TRIGGER) {
            binding = at;
            break;
        }
    }
    for (size_t i = 0; i < sizeof(shown) / sizeof(shown[0]); i++) {
        if (shown[i].binding == port_controls_on_controller(binding)) {
            return shown[i].button;
        }
    }
#else
    (void)action;
#endif
    return PORT_PAD_OTHER;
}

#ifndef KF4_HAVE_SDL
static void set_captured(int captured) {
    (void)captured;
}

void port_controls_binding_label(int binding, char *out, size_t size) {
    (void)binding;
    snprintf(out, size, "-");
}

void port_controls_binding_text(int binding, char *out, size_t size) {
    (void)binding;
    snprintf(out, size, "none");
}

int port_controls_binding_parse(const char *text, int *binding) {
    (void)text;
    *binding = BINDING_NONE;
    return 0;
}

void port_controls_listen(int action, int slot) {
    (void)action;
    (void)slot;
}

int port_controls_listening(int *action, int *slot) {
    (void)action;
    (void)slot;
    return 0;
}

void port_controls_listen_cancel(void) {
}

void port_controls_sample_mouse(void) {
}

double port_controls_mouse_rest_s(void) {
    return 1.0;
}

PortDevice port_controls_device(void) {
    return PORT_DEVICE_KEYS;
}
#else
#define B_UP 0x0010u
#define B_DOWN 0x0040u
#define B_SELECT 0x0001u
#define B_START 0x0008u
#define B_TRIANGLE 0x1000u
#define B_CIRCLE 0x2000u
#define B_CROSS 0x4000u
#define B_SQUARE 0x8000u
#define TAP_BUTTONS (B_SELECT | B_START | B_TRIANGLE | B_CIRCLE | B_CROSS | B_SQUARE)
#define TAP_MS 100u
#define LISTEN_MS 5000u

/* ---- Names ------------------------------------------------------------------------------------ */
typedef struct {
    int code; /* a BINDING_MOUSE's */
    const char *id;
    const char *label;
} MouseInput;
static const MouseInput mouse_inputs[] = {
    {SDL_BUTTON_LEFT, "left", OWN_WORD("Mouse left")},
    {SDL_BUTTON_MIDDLE, "middle", OWN_WORD("Mouse middle")},
    {SDL_BUTTON_RIGHT, "right", OWN_WORD("Mouse right")},
    {SDL_BUTTON_X1, "x1", OWN_WORD("Mouse 4")},
    {SDL_BUTTON_X2, "x2", OWN_WORD("Mouse 5")},
    {MOUSE_WHEEL_UP, "wheel_up", OWN_WORD("Mouse wheel up")},
    {MOUSE_WHEEL_DOWN, "wheel_down", OWN_WORD("Mouse wheel down")},
};
#define MOUSE_INPUT_COUNT (sizeof(mouse_inputs) / sizeof(mouse_inputs[0]))

/* The mouse's input of a BINDING_MOUSE's code, NULL none */
static const MouseInput *mouse_input(int code) {
    for (size_t i = 0; i < MOUSE_INPUT_COUNT; i++) {
        if (mouse_inputs[i].code == code) {
            return &mouse_inputs[i];
        }
    }
    return NULL;
}

/* The Wii Remote's own names, while it is what the player uses (port/include/port/wii_remote.h); NULL for the rest */
static const char *wii_label(int button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "Wii A";
    case SDL_GAMEPAD_BUTTON_EAST: return "Wii B";
    case SDL_GAMEPAD_BUTTON_WEST: return "Wii 1";
    case SDL_GAMEPAD_BUTTON_NORTH: return "Wii 2";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "Wii C";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "Wii Z";
    case SDL_GAMEPAD_BUTTON_BACK: return "Wii -";
    case SDL_GAMEPAD_BUTTON_START: return "Wii +";
    case SDL_GAMEPAD_BUTTON_GUIDE: return "Wii Home";
    case SDL_GAMEPAD_BUTTON_MISC2: return "Wii swing";
    default: return NULL;
    }
}

/* the PlayStation's name next to the controller's own, as SDL lays the buttons out (Xbox's) */
static const char *pad_label(int button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "Pad A";
    case SDL_GAMEPAD_BUTTON_EAST: return "Pad B";
    case SDL_GAMEPAD_BUTTON_WEST: return "Pad X";
    case SDL_GAMEPAD_BUTTON_NORTH: return "Pad Y";
    case SDL_GAMEPAD_BUTTON_BACK: return "Pad Back";
    case SDL_GAMEPAD_BUTTON_GUIDE: return "Pad Guide";
    case SDL_GAMEPAD_BUTTON_START: return "Pad Start";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "Pad left stick";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "Pad right stick";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "Pad LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "Pad RB";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "Pad up";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "Pad down";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "Pad left";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "Pad right";
    case SDL_GAMEPAD_BUTTON_MISC1: return "Pad mute / share";
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "Pad touchpad";
    case SDL_GAMEPAD_BUTTON_MISC2: return "Pad extra 2";
    case SDL_GAMEPAD_BUTTON_MISC3: return "Pad left trigger click";
    case SDL_GAMEPAD_BUTTON_MISC4: return "Pad right trigger click";
    case SDL_GAMEPAD_BUTTON_MISC5: return "Pad extra 5";
    case SDL_GAMEPAD_BUTTON_MISC6: return "Pad extra 6";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return "Pad right paddle 1";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return "Pad left paddle 1";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return "Pad right paddle 2";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return "Pad left paddle 2";
    default: return NULL;
    }
}

void port_controls_binding_label(int binding, char *out, size_t size) {
    int code = BINDING_CODE(port_controls_on_controller(binding));
    const MouseInput *input;
    const char *name;

    switch (BINDING_KIND(binding)) {
    case BINDING_KEY:
        name = SDL_GetScancodeName((SDL_Scancode)code);
        snprintf(out, size, "%s", name && *name ? name : "?");
        return;
    case BINDING_MOUSE:
        input = mouse_input(code);
        snprintf(out, size, "%s", input != NULL ? input->label : "Mouse ?");
        return;
    case BINDING_PAD:
        name = pc.device == PORT_DEVICE_WII_REMOTE ? wii_label(code) : NULL;
        name = name != NULL ? name : pad_label(code);
        if (name == NULL) {
            name = SDL_GetGamepadStringForButton((SDL_GamepadButton)code);
            snprintf(out, size, "Pad %s", name ? name : "?");
        } else {
            snprintf(out, size, "%s", name);
        }
        return;
    case BINDING_TRIGGER:
        snprintf(out, size, "%s", code == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? "Pad LT" : "Pad RT");
        return;
    case BINDING_JOY:
        snprintf(out, size, "Pad button %d", code); /* (the joystick's own number, as SDL gives it) */
        return;
    default:
        snprintf(out, size, "-");
        return;
    }
}

void port_controls_binding_text(int binding, char *out, size_t size) {
    int code = BINDING_CODE(binding);
    const MouseInput *input;
    const char *name = NULL;

    switch (BINDING_KIND(binding)) {
    case BINDING_KEY:
        name = SDL_GetScancodeName((SDL_Scancode)code);
        snprintf(out, size, "key:%s", name ? name : "");
        return;
    case BINDING_MOUSE:
        input = mouse_input(code);
        snprintf(out, size, "mouse:%s", input != NULL ? input->id : "");
        return;
    case BINDING_PAD:
        name = SDL_GetGamepadStringForButton((SDL_GamepadButton)code);
        snprintf(out, size, "pad:%s", name ? name : "");
        return;
    case BINDING_TRIGGER:
        name = SDL_GetGamepadStringForAxis((SDL_GamepadAxis)code);
        snprintf(out, size, "trigger:%s", name ? name : "");
        return;
    case BINDING_JOY:
        snprintf(out, size, "joy:%d", code);
        return;
    default:
        snprintf(out, size, "none");
        return;
    }
}

int port_controls_binding_parse(const char *text, int *binding) {
    *binding = BINDING_NONE;
    if (strcmp(text, "none") == 0) {
        return 1;
    }
    if (strncmp(text, "key:", 4) == 0) {
        SDL_Scancode key = SDL_GetScancodeFromName(text + 4);

        if (key == SDL_SCANCODE_UNKNOWN) {
            return 0;
        }
        *binding = BINDING_KEY | (int)key;
        return 1;
    }
    if (strncmp(text, "mouse:", 6) == 0) {
        for (size_t i = 0; i < MOUSE_INPUT_COUNT; i++) {
            if (strcmp(text + 6, mouse_inputs[i].id) == 0) {
                *binding = BINDING_MOUSE | mouse_inputs[i].code;
                return 1;
            }
        }
        return 0;
    }
    if (strncmp(text, "pad:", 4) == 0) {
        SDL_GamepadButton button = SDL_GetGamepadButtonFromString(text + 4);

        if (button == SDL_GAMEPAD_BUTTON_INVALID) {
            return 0;
        }
        *binding = BINDING_PAD | (int)button;
        return 1;
    }
    if (strncmp(text, "trigger:", 8) == 0) {
        SDL_GamepadAxis axis = SDL_GetGamepadAxisFromString(text + 8);

        if (axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
            return 0;
        }
        *binding = BINDING_TRIGGER | (int)axis;
        return 1;
    }
    if (strncmp(text, "joy:", 4) == 0) {
        int button = atoi(text + 4);

        if (button < 0 || button > 255) {
            return 0;
        }
        *binding = BINDING_JOY | button;
        return 1;
    }
    return 0;
}


/* ---- Rebinding -------------------------------------------------------------------------------- */
void port_controls_listen(int action, int slot) {
    if (action < 0 || action >= ACTION_COUNT || slot < 0 || slot >= BINDING_SLOTS) {
        return;
    }
    pc.listen_action = action;
    pc.listen_slot = slot;
    pc.listen_pulled = BINDING_NONE;
    pc.listen_until = (uint32_t)SDL_GetTicks() + LISTEN_MS;
}

int port_controls_listening(int *action, int *slot) {
    if (pc.listen_action >= 0 && (int32_t)(pc.listen_until - (uint32_t)SDL_GetTicks()) <= 0) {
        pc.listen_action = -1;
    }
    if (pc.listen_action < 0) {
        return 0;
    }
    if (action) {
        *action = pc.listen_action;
    }
    if (slot) {
        *slot = pc.listen_slot;
    }
    return 1;
}

void port_controls_listen_cancel(void) {
    pc.listen_action = -1;
}

static void listened(int binding) {
    bindings[pc.listen_action][pc.listen_slot] = binding;
    pc.listen_action = -1;
    port_gs_glyph_keys_changed();
}

/* Whether the gamepad's mapping gives this joystick button a gamepad button of its own: then the gamepad's event is
   the one to bind (the button works as that gamepad button everywhere), and the raw joystick event is not. A button
   the mapping does not name (a paddle, an extra one) is bound as BINDING_JOY. */
static int joystick_button_mapped(SDL_JoystickID id, int button) {
    SDL_Gamepad *pad = SDL_GetGamepadFromID(id);
    char needle[16];
    const char *at;
    char *mapping;
    size_t length;
    int mapped = 0;

    if (pad == NULL) {
        return 0; /* (not a gamepad: the joystick's own button is all there is) */
    }
    mapping = SDL_GetGamepadMapping(pad);
    if (mapping == NULL) {
        return 0;
    }
    snprintf(needle, sizeof(needle), ":b%d", button);
    length = strlen(needle);
    for (at = strstr(mapping, needle); at != NULL && !mapped; at = strstr(at + 1, needle)) {
        char after = at[length];

        mapped = after == ',' || after == '\0'; /* (":b5" is not a part of ":b50") */
    }
    SDL_free(mapping);
    return mapped;
}

/* The wheel's binding a wheel event turns, BINDING_NONE for less than a notch (a smooth wheel) or sideways */
static int wheel_binding(const SDL_MouseWheelEvent *wheel) {
    return wheel->integer_y > 0   ? BINDING_MOUSE | MOUSE_WHEEL_UP
           : wheel->integer_y < 0 ? BINDING_MOUSE | MOUSE_WHEEL_DOWN
                                  : BINDING_NONE;
}

/* Whether the waiting slot takes a mouse button or the wheel: a key's slot, but not one of the menus' own buttons', where
   the mouse has its settings (Mouse in Menus) */
static int listening_for_mouse(void) {
    return pc.listen_slot < BINDING_PAD_SLOT && pc.listen_action < ACTION_HELD_COUNT;
}

/* A trigger pulled while a slot waits is bound, or on a controller whose triggers click (a GameCube's) bound when let
   go: pressed on to the click it is the click that is, a button of its own */
static void listen_trigger(const SDL_GamepadAxisEvent *event) {
    const int left = event->axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
    const int binding = BINDING_TRIGGER | event->axis;
    SDL_Gamepad *pad = SDL_GetGamepadFromID(event->which);

    if (!left && event->axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        return;
    }
    if (event->value > trigger_down()) {
        pc.listen_pulled = binding;
        if (!SDL_GamepadHasButton(pad, left ? SDL_GAMEPAD_BUTTON_MISC3 : SDL_GAMEPAD_BUTTON_MISC4)) {
            listened(binding);
        }
    } else if (pc.listen_pulled == binding) {
        listened(binding);
    }
}

/* While a slot waits: the keyboard, the mouse and the controller go to it, not to the overlay. The
   releases still reach the overlay, which saw the presses before. The first two slots take the keyboard's and
   the mouse's, the last two the controller's (a button, a trigger, or an extra button the mapping does not name). */
static int listen_event(const SDL_Event *event) {
    int pad_slot = pc.listen_slot >= BINDING_PAD_SLOT;

    if (!port_controls_listening(NULL, NULL)) {
        return 0;
    }
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
        if (event->key.repeat) {
            return 1;
        }
        if (event->key.scancode == SDL_SCANCODE_F1) {
            pc.listen_action = -1;
        } else if (event->key.scancode == SDL_SCANCODE_DELETE) {
            listened(BINDING_NONE);
        } else if (!pad_slot) {
            listened(BINDING_KEY | event->key.scancode);
        }
        return 1;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (listening_for_mouse() && event->button.button >= 1 && event->button.button <= 5) {
            listened(BINDING_MOUSE | event->button.button);
        }
        return 1;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (pad_slot) {
            listened(port_controls_on_controller(BINDING_PAD | event->gbutton.button));
        }
        return 1;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (pad_slot) {
            listen_trigger(&event->gaxis);
        }
        return 1;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        /* a raw button: bound only when the mapping does not name it, else the gamepad's event follows */
        if (pad_slot && !joystick_button_mapped(event->jbutton.which, event->jbutton.button)) {
            listened(BINDING_JOY | event->jbutton.button);
        }
        return 1;
    case SDL_EVENT_MOUSE_WHEEL:
        if (listening_for_mouse() && wheel_binding(&event->wheel) != BINDING_NONE) {
            listened(wheel_binding(&event->wheel));
        }
        return 1;
    case SDL_EVENT_TEXT_INPUT:
        return 1;
    default:
        return 0;
    }
}

/* ---- Reading ---------------------------------------------------------------------------------- */
#define MOTION_SETTLE_MS 150u /* after the mouse is held or let go, motion is SDL's warp, not the player's */
#define STICK_USED 16384      /* a controller's stick pushed this far is the controller in use */
#define CURSOR_IDLE_MS 2500u

/* Used at every input poll, even while an overlay pauses the game. Don't hide the desktop cursor on focus loss. */
static void update_cursor(void) {
    int show = !pc.captured && (!pc.focused || SDL_GetTicks() - pc.mouse_activity < CURSOR_IDLE_MS);

    if (show != SDL_CursorVisible()) {
        if (show) {
            SDL_ShowCursor();
        } else {
            SDL_HideCursor();
        }
    }
}

static void set_captured(int captured) {
    if (captured == pc.captured) {
        return;
    }
    pc.captured = captured;
    pc.yaw = pc.pitch = 0.0;
    lead_waiting();
    if (port_video_window() != NULL) {
        SDL_SetWindowRelativeMouseMode(port_video_window(), captured != 0);
    }
    SDL_GetRelativeMouseState(NULL, NULL); /* motion before the change is dropped */
    pc.motion_after = SDL_GetTicks() + MOTION_SETTLE_MS;
    update_cursor();
}

/* The game blocked while a layer over it (the player menu, the full map, the profiler's
   text field) holds the input, and the mouse let go. Only port_controls_read sets it, from port_overlay_holds_input
   at each vblank: one place decides, so a layer opened over another (F1 over the map) and closed again, or one that
   closes while nothing is drawn, cannot leave it wrong. */
static void set_blocked(int blocked) {
    if (blocked && !pc.blocked) {
        set_captured(0);
    }
    if (!blocked && pc.blocked) {
        pc.unblocked = 1;
    }
    pc.blocked = blocked;
    update_cursor();
}

/* A controller's button or stick: the mouse no longer turns the view (port_mouse_turning). (No events reach here
   while a pad script plays, so its runs repeat.) */
static void controller_used(void) {
    pc.mouse_turning = 0;
}

PortDevice port_controls_device(void) {
    return pc.device;
}

/* The device the menus' buttons follow is now this one: they are drawn again if it changed (glyphs auto) */
static void device_now(PortDevice device) {
    pc.device_used = 1;
    if (pc.device != device) {
        pc.device = device;
        port_gs_glyph_device_changed();
    }
}

/* A controller's kind, by SDL's id of it */
static PortDevice pad_device(SDL_JoystickID id) {
    if (port_wii_remote_is(id)) {
        return PORT_DEVICE_WII_REMOTE;
    }
    switch (SDL_GetGamepadTypeForID(id)) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
        return PORT_DEVICE_PLAYSTATION_PAD;
#if SDL_VERSION_ATLEAST(3, 4, 0) /* (an older SDL has no name for it) */
    case SDL_GAMEPAD_TYPE_GAMECUBE:
        return PORT_DEVICE_GAMECUBE_PAD;
#endif
    default:
        return PORT_DEVICE_OTHER_PAD;
    }
}

/* The menus' glyphs follow the last device used. Only mouse input resets the cursor's idle timer. */
static void note_device(const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
        if (!event->key.repeat) {
            device_now(PORT_DEVICE_KEYS);
        }
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_GAMEPAD_REMAPPED: /* (known for a GameCube one a moment after it connected) */
        if (!pc.device_used && pc.device != pad_device(event->gdevice.which)) {
            pc.device = pad_device(event->gdevice.which);
            port_gs_glyph_device_changed();
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        controller_used();
        device_now(pad_device(event->gbutton.which));
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        controller_used();
        device_now(pad_device(event->jbutton.which));
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (event->gaxis.value > STICK_USED || event->gaxis.value < -STICK_USED) {
            controller_used();
            device_now(pad_device(event->gaxis.which));
        }
        break;
    case SDL_EVENT_MOUSE_MOTION: {
        uint64_t now = SDL_GetTicks();

        if ((event->motion.xrel != 0.0f || event->motion.yrel != 0.0f) && now >= pc.motion_after) {
            pc.mouse_activity = now;
            device_now(PORT_DEVICE_KEYS);
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_WHEEL:
        pc.mouse_activity = SDL_GetTicks();
        device_now(PORT_DEVICE_KEYS);
        break;
    default:
        break;
    }
}

/* A trigger is an axis: the event that takes it past the point where it counts as pressed is its press */
static void note_trigger(const SDL_Event *event) {
    int bit, down;

    pc.trigger_pressed = BINDING_NONE;
    if (event->type != SDL_EVENT_GAMEPAD_AXIS_MOTION || (event->gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER &&
                                                         event->gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
        return;
    }
    bit = event->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? 1 : 2;
    down = event->gaxis.value > trigger_down();
    if (down && !(pc.triggers_down & bit)) {
        pc.trigger_pressed = BINDING_TRIGGER | event->gaxis.axis;
    }
    pc.triggers_down = down ? pc.triggers_down | bit : pc.triggers_down & ~bit;
}

int port_controls_event(const void *sdl_event) {
    const SDL_Event *event = sdl_event;

    note_trigger(event); /* (before a slot takes it: held on after, it is no new press) */
    if (listen_event(event)) {
        return 1;
    }
    note_device(event);
    if (event->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        pc.focused = 0;
        pc.toggles = (WalkToggles){0};
        set_captured(0);
    } else if (event->type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        pc.focused = 1;
        pc.unblocked = 1; /* the click that brought the window back does nothing */
    }
    if (event->type >= SDL_EVENT_WINDOW_FIRST && event->type <= SDL_EVENT_WINDOW_LAST) {
        update_cursor();
    }
    if (event->type == SDL_EVENT_MOUSE_WHEEL && port_options.input == NULL && !pc.blocked) {
        /* (whole notches: a smooth wheel's fractions add up to one first) */
        pc.wheel += event->wheel.integer_y;
    }
    return 0;
}

/* The wheel presses what it is bound to: the player walks about with the mouse held (a menu, a message or the map has
   the wheel for its own) */
static int wheel_plays(void) {
    return in_play_at_any_speed() && pc.captured && !port_overlay_holds_input();
}

/* The binding a press is (as a Western PS2 has it), BINDING_NONE for any other event */
static int event_binding(const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
        return event->key.repeat ? BINDING_NONE : BINDING_KEY | (int)event->key.scancode;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        return port_controls_on_controller(BINDING_PAD | event->gbutton.button);
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
        return BINDING_JOY | event->jbutton.button;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        return BINDING_MOUSE | event->button.button;
    case SDL_EVENT_MOUSE_WHEEL:
        return wheel_plays() ? wheel_binding(&event->wheel) : BINDING_NONE;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        return pc.trigger_pressed;
    default:
        return BINDING_NONE;
    }
}

int port_controls_event_presses(const void *sdl_event, int action) {
    int pressed = event_binding(sdl_event);

    for (int slot = 0; slot < BINDING_SLOTS; slot++) {
        if (pressed != BINDING_NONE && port_controls_binding(action, slot) == pressed) {
            return 1;
        }
    }
    return 0;
}

int port_controls_menu_row_pressed(const void *sdl_event) {
    int pressed = event_binding(sdl_event);

    tables_init();
    return BINDING_KIND(pressed) == BINDING_MOUSE ? -1 : menu_buttons_row(bindings, pressed);
}

static int binding_down(int binding, const bool *keys, unsigned int mouse, SDL_Gamepad *controller) {
    int code = BINDING_CODE(port_controls_on_controller(binding));

    switch (BINDING_KIND(binding)) {
    case BINDING_KEY:
        return pc.focused && code < SDL_SCANCODE_COUNT && keys[code];
    case BINDING_MOUSE:
        return (mouse >> code & 1u) != 0;
    case BINDING_PAD:
        return controller != NULL && SDL_GetGamepadButton(controller, (SDL_GamepadButton)code);
    case BINDING_TRIGGER:
        return controller != NULL && SDL_GetGamepadAxis(controller, (SDL_GamepadAxis)code) > trigger_down();
    case BINDING_JOY: {
        /* a button the gamepad's mapping does not name (a paddle, an extra): the joystick under the gamepad has it */
        SDL_Joystick *stick = controller != NULL ? SDL_GetGamepadJoystick(controller) : NULL;

        return stick != NULL && SDL_GetNumJoystickButtons(stick) > code && SDL_GetJoystickButton(stick, code);
    }
    default:
        return 0;
    }
}

/* How much of the run `binding`, one of Run's, asks for: a trigger by its pull, anything else all or nothing */
static int run_binding_percent(int binding, const bool *keys, unsigned int mouse, SDL_Gamepad *controller) {
    if (BINDING_KIND(binding) == BINDING_TRIGGER) {
        return controller != NULL ? run_pull_percent(SDL_GetGamepadAxis(controller, (SDL_GamepadAxis)BINDING_CODE(binding)))
                                  : 0;
    }
    return binding_down(binding, keys, mouse, controller) ? RUN_PULL_FULL : 0;
}

/* Whether a controller layout presses `action` in play: one of the buttons it gives the action is down (0 for an
   action it leaves to the player's binding) */
static int layout_held(ControllerLayout play_layout, int action, SDL_Gamepad *controller) {
    int given[4];
    int count = controller_layout_play_bindings(play_layout, action, given, 4);
    int i;

    for (i = 0; i < count; i++) {
        if (binding_down(given[i], NULL, 0, controller)) {
            return 1;
        }
    }
    return 0;
}

/* a stick from two actions: 0x00 or 0xFF along each axis held, 0x80 otherwise */
static int action_axis(uint64_t held, int low, int high) {
    int l = (held >> low & 1u) != 0;
    int h = (held >> high & 1u) != 0;

    return l && !h ? 0x00 : h && !l ? 0xFF : 0x80;
}

#define WALK_BACK_STICK 0x2000 /* the left stick this far back walks back (libpad.c's middle ends there) */
#define RELEASE_AFTER_MS 250u /* out of play this long before the mouse is let go */
#define SAMPLE_EVERY_S 0.0005 /* the mouse read between vblanks no more often than this */
#define SAMPLE_IDLE_S 0.004   /* and this while a controller is what was used last (the mouse's first motion ends it) */

/* The mouse's motion can be read for instant mouse look now */
static int mouse_readable(void) {
    return port_options.input == NULL && !port_options.headless && lead_on() && !pc.blocked && pc.captured &&
           in_gameplay();
}

double port_controls_mouse_rest_s(void) {
    if (diag_spin_rad_s() != 0.0) {
        return SAMPLE_EVERY_S;
    }
    if (!mouse_readable()) {
        return 1.0;
    }
    return pc.device == PORT_DEVICE_KEYS ? SAMPLE_EVERY_S : SAMPLE_IDLE_S;
}

void port_controls_sample_mouse(void) {
    static double next_s;
    double now;
    float dx = 0.0f, dy = 0.0f; /* (pixels, with a high-resolution mouse's fractions) */

    if (diag_spin_rad_s() != 0.0) {
        if (lead_on() && in_gameplay() && diag_spin_add()) {
            lead_waiting();
        }
        return;
    }
    if (!mouse_readable()) {
        return;
    }
    now = port_wall_seconds();
    if (now < next_s) {
        return;
    }
    next_s = now + SAMPLE_EVERY_S;
    SDL_PumpEvents(); /* (the other events wait in SDL's queue for libpad's poll at the vblank) */
    SDL_GetRelativeMouseState(&dx, &dy);
    if (dx == 0.0f && dy == 0.0f) {
        return;
    }
    pc.yaw += dx * RADIANS_PER_PIXEL * sensitivity;
    pc.pitch += (invert_y ? dy : -dy) * RADIANS_PER_PIXEL * sensitivity;
    lead_waiting();
}

/* A place in the window (its units) as a fraction of the menus' 4:3 2D (port_menu_pointer_mouse); 0 with no picture.
   With widescreen the 2D is squeezed into the picture's 4:3 middle (port/platform/gs.c). */
static int window_to_2d(SDL_Window *window, double at_x, double at_y, double *x, double *y) {
    int out_w = 0, out_h = 0, place_x, place_y, place_w, place_h;

    SDL_GetWindowSize(window, &out_w, &out_h);
    port_video_fit(out_w, out_h, &place_x, &place_y, &place_w, &place_h);
    if (place_w <= 0 || place_h <= 0) {
        return 0;
    }
    *x = (at_x - place_x + 0.5) / place_w;
    *y = (at_y - place_y + 0.5) / place_h;
    if (port_widescreen()) {
        PortShape shape = port_picture_shape();
        double squeeze = (double)port_shape_squeeze_num(shape) / (double)port_shape_squeeze_den(shape);

        *x = (*x - (1.0 - squeeze) / 2.0) / squeeze;
    }
    return 1;
}

/* Where the mouse is over the menus' 2D: 0 when it is not over the window */
static int mouse_over_2d(double *x, double *y) {
    SDL_Window *window = SDL_GetMouseFocus();
    float mouse_x = 0.0f, mouse_y = 0.0f;

    if (window == NULL) {
        return 0;
    }
    SDL_GetMouseState(&mouse_x, &mouse_y);
    return window_to_2d(window, mouse_x, mouse_y, x, y);
}

/* The Wii Remote's arrow (port/include/port/wii_remote.h) as the menus' pointer; 0 when it shows none */
static int feed_wii_arrow(void) {
    static double previous_x, previous_y;
    static int was_clicking;
    double x, y;
    int width = 0, height = 0, clicking;

    if (!port_wii_remote_arrow(&x, &y, &clicking)) {
        was_clicking = 0;
        return 0;
    }
    SDL_GetWindowSize(port_video_window(), &width, &height);
    if (!window_to_2d(port_video_window(), x * width, y * height, &x, &y)) {
        return 0;
    }
    /* (a hand is never quite still: it points anew once it has moved some) */
    port_menu_pointer_mouse(x, y, fabs(x - previous_x) + fabs(y - previous_y) > 0.01, clicking && !was_clicking);
    if (fabs(x - previous_x) + fabs(y - previous_y) > 0.01) {
        previous_x = x;
        previous_y = y;
    }
    was_clicking = clicking;
    return 1;
}

/* The menus' pointer (port/include/port/menu_pointer.h): the mouse and the left button's new presses, while the
   mouse is let go outside play; not under a pad script or a recording, whose pad alone must say what happens */
static void feed_menu_pointer(int pointing, unsigned int mouse) {
    static unsigned int previous_mouse;
    static double previous_x = -1.0, previous_y = -1.0;
    unsigned int left = 1u << SDL_BUTTON_LEFT;
    double x = -1.0, y = -1.0;
    int clicks;

    if (port_options.input != NULL || port_options.record_input != NULL) {
        return;
    }
    if (pointing && feed_wii_arrow()) {
        previous_mouse = mouse;
        return;
    }
    if (!pointing || !pc.focused || !mouse_over_2d(&x, &y)) {
        previous_mouse = mouse;
        port_menu_pointer_mouse(-1.0, -1.0, 0, 0);
        return;
    }
    clicks = (mouse & left) && !(previous_mouse & left);
    previous_mouse = mouse;
    port_menu_pointer_mouse(x, y, x != previous_x || y != previous_y, clicks);
    previous_x = x;
    previous_y = y;
}

/* The controller buttons bound to the hands mod's keys */
typedef struct {
    int count;
    int binding[HANDS_KEY_COUNT * (BINDING_SLOTS - BINDING_PAD_SLOT)];
} HandsPadBindings;

static HandsPadBindings hands_pad_bindings(void) {
    HandsPadBindings list = {0, {0}};
    int action;
    int binding;

    for (action = 0; action < ACTION_COUNT; action++) {
        int slot;

        for (slot = BINDING_PAD_SLOT; slot < BINDING_SLOTS; slot++) {
            binding = bindings[action][slot];
            if (hands_key_of(action) >= 0 && BINDING_KIND(binding) >= BINDING_PAD &&
                list.count < (int)(sizeof(list.binding) / sizeof(list.binding[0]))) {
                list.binding[list.count++] = binding;
            }
        }
    }
    return list;
}

static int binding_listed(HandsPadBindings list, int binding) {
    int i;

    for (i = 0; i < list.count; i++) {
        if (list.binding[i] == binding) {
            return 1;
        }
    }
    return 0;
}

/* Whether the controller button `binding` is one of the action's */
static int on_controller_slots(int action, int binding) {
    for (int slot = BINDING_PAD_SLOT; slot < BINDING_SLOTS; slot++) {
        if (bindings[action][slot] == binding) {
            return 1;
        }
    }
    return 0;
}

/* Whether a direction of the d-pad opens the map too: then it is the map's in play and the menus' cursor's elsewhere,
   as the hands mod's d-pad is */
static int shared_with_map(int action, int binding) {
    if (!port_automap.enabled || BINDING_KIND(binding) < BINDING_PAD || !on_controller_slots(ACTION_MAP, binding)) {
        return 0;
    }
    if (action != ACTION_MAP) {
        return action >= ACTION_UP && action <= ACTION_RIGHT;
    }
    for (int dpad = ACTION_UP; dpad <= ACTION_RIGHT; dpad++) {
        if (on_controller_slots(dpad, binding)) {
            return 1;
        }
    }
    return 0;
}

/* The keys and buttons down now, as read once a vblank */
typedef struct {
    const bool *keys;
    unsigned int mouse; /* bit n: SDL's mouse button n */
    SDL_Gamepad *controller;
} InputsDown;

/* The actions they hold, a bit each */
typedef struct {
    uint64_t keys; /* from the keyboard and mouse */
    uint64_t pad;  /* from the controller */
} HeldActions;

/* What the buttons do now. By the game's frames, however long they take: a slow one is not a menu, and a held attack
   stays held through it. */
static ButtonsUse buttons_use(void) {
    return in_play_at_any_speed() ? BUTTONS_IN_PLAY : BUTTONS_IN_MENUS;
}

int port_controls_in_menus(void) {
    return buttons_use() == BUTTONS_IN_MENUS;
}

static HeldActions held_actions(const InputsDown *down, ButtonsUse use) {
    HeldActions held = {0, 0};
    HandsPadBindings hands_pad = hands_pad_bindings();
    ControllerLayout play_layout = in_gameplay() ? layout : CONTROLLER_LAYOUT_ORIGINAL;
    int action, slot;

    for (action = 0; action < ACTION_COUNT; action++) {
        if (layout_held(play_layout, action, down->controller)) {
            held.pad |= (uint64_t)1 << action;
        }
        for (slot = 0; slot < BINDING_SLOTS; slot++) {
            int binding = bindings[action][slot];
            int pressed = menu_buttons_pressed(bindings, use, action, slot);

            if (pressed < 0) {
                continue;
            }
            /* a controller layout's in play: it replaces the action's default controller buttons, and what it
               takes presses nothing else; a button the player bound themselves stays theirs. An extra button
               (BINDING_JOY: a paddle) is never a layout's, so it stays the player's. */
            if ((BINDING_KIND(binding) == BINDING_PAD || BINDING_KIND(binding) == BINDING_TRIGGER) &&
                !controller_layout_keeps(play_layout, action, binding, &default_bindings[action][BINDING_PAD_SLOT],
                                         BINDING_SLOTS - BINDING_PAD_SLOT)) {
                continue;
            }
            /* the hands mod: a controller button of a hand's (the d-pad) is the hand's in play and the game's
               elsewhere (the menus' cursor) */
            if (port_hands.enabled && BINDING_KIND(binding) >= BINDING_PAD && binding_listed(hands_pad, binding) &&
                (hands_key_of(action) >= 0) != (in_gameplay() != 0)) {
                continue;
            }
            if (shared_with_map(action, binding) && (action == ACTION_MAP) != (use == BUTTONS_IN_PLAY)) {
                continue;
            }
            if (action == ACTION_RUN ? run_binding_percent(binding, down->keys, down->mouse, down->controller) > 0
                                     : binding_down(binding, down->keys, down->mouse, down->controller)) {
                if (BINDING_KIND(binding) >= BINDING_PAD) {
                    held.pad |= (uint64_t)1 << pressed;
                } else {
                    held.keys |= (uint64_t)1 << pressed;
                }
            }
        }
    }
    return held;
}

/* How much of the run is asked for, Run being held: the most of its bindings */
static int run_held_percent(const InputsDown *down) {
    int most = 0;

    for (int slot = 0; slot < BINDING_SLOTS; slot++) {
        const int percent = run_binding_percent(bindings[ACTION_RUN][slot], down->keys, down->mouse, down->controller);

        most = percent > most ? percent : most;
    }
    return most;
}

/* The actions a button already down has come to press because play stopped or went on, until now something else's: they
   wait until it is let go (the button that opened the game's menu does nothing in it, and the one that left it does not
   attack) */
static uint64_t changed_meaning(const InputsDown *down, ButtonsUse use, HeldActions now) {
    HeldActions before;

    if (use == pc.previous_use) {
        return 0;
    }
    before = held_actions(down, pc.previous_use);
    pc.previous_use = use;
    return (now.keys | now.pad) & ~(before.keys | before.pad);
}

/* The actions of a button that opens the player menu together with Start, both being down: they wait until it is let go.
   Start alone closes that menu, so the other button would come to the game behind it (a GameCube's Z: the map). */
static uint64_t start_pair_actions(SDL_Gamepad *controller) {
    uint32_t has = 0, down = 0;
    uint64_t actions_of_pair = 0;

    if (controller == NULL || !SDL_GetGamepadButton(controller, SDL_GAMEPAD_BUTTON_START) ||
        port_wii_remote_is(SDL_GetGamepadID(controller))) { /* (Home opens it there) */
        return 0;
    }
    for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT && button < 32; button++) {
        has |= (uint32_t)SDL_GamepadHasButton(controller, (SDL_GamepadButton)button) << button;
        down |= (uint32_t)SDL_GetGamepadButton(controller, (SDL_GamepadButton)button) << button;
    }
    for (int button = 0; button < SDL_GAMEPAD_BUTTON_COUNT && button < 32; button++) {
        if (button == SDL_GAMEPAD_BUTTON_START || !(down >> button & 1u) ||
            !menu_buttons_open_menu(has, 1u << SDL_GAMEPAD_BUTTON_START, button)) {
            continue;
        }
        for (int action = 0; action < ACTION_HELD_COUNT; action++) {
            if (on_controller_slots(action, port_controls_on_controller(BINDING_PAD | button))) {
                actions_of_pair |= (uint64_t)1 << action;
            }
        }
    }
    return actions_of_pair;
}

/* The player walks back, by any means: the key, a button the game walks back with (the d-pad's down), or the
   controller's left stick */
static int walks_back(uint64_t held, unsigned int buttons, SDL_Gamepad *controller) {
    if ((held >> ACTION_LEFT_STICK_DOWN & 1u) || (buttons & port_walk_keys_buttons().back)) {
        return 1;
    }
    return controller != NULL && SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTY) > WALK_BACK_STICK;
}

/* The player walks any way, by a key, a button or the controller's left stick */
static int walks(uint64_t held, unsigned int buttons, SDL_Gamepad *controller) {
    const MoveButtons move = port_walk_keys_buttons();
    const uint64_t keys = (uint64_t)1 << ACTION_LEFT_STICK_UP | (uint64_t)1 << ACTION_LEFT_STICK_DOWN |
                          (uint64_t)1 << ACTION_LEFT_STICK_LEFT | (uint64_t)1 << ACTION_LEFT_STICK_RIGHT;

    if ((held & keys) || (buttons & (move.forward | move.back | move.step_left | move.step_right))) {
        return 1;
    }
    return controller != NULL && (abs(SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTX)) > WALK_BACK_STICK ||
                                  abs(SDL_GetGamepadAxis(controller, SDL_GAMEPAD_AXIS_LEFTY)) > WALK_BACK_STICK);
}

/* The wheel's notches since the last read as presses of what it is bound to: the MOUSE_WHEEL_ directions down now, as
   bits of a mask of mouse buttons */
static unsigned int read_wheel(void) {
    unsigned int down;

    if (!wheel_plays()) {
        pc.wheel_presses = (WheelPresses){0};
        return 0;
    }
    wheel_presses_turn(&pc.wheel_presses, pc.wheel);
    pc.wheel = 0; /* (not the menus' cursor's too) */
    down = wheel_presses_read(&pc.wheel_presses);
    return (down >> WHEEL_UP & 1u) << MOUSE_WHEEL_UP | (down >> WHEEL_DOWN & 1u) << MOUSE_WHEEL_DOWN;
}

/* Once a vblank: the keyboard, mouse and controller into libpad's buttons and the sticks' keys */
void port_controls_read(unsigned int *buttons, int axis[4], void *sdl_controller) {
    SDL_Gamepad *controller = sdl_controller;
    const bool *keys = SDL_GetKeyboardState(NULL);
    uint32_t now = (uint32_t)SDL_GetTicks();
    unsigned int pressed = 0;     /* from the keyboard and mouse */
    unsigned int pad = 0;         /* from the controller */
    unsigned int mouse = 0;       /* bit n: SDL's mouse button n */
    unsigned int menu = 0;        /* the mouse outside play */
    unsigned int walk = 0;        /* the walk keys' buttons (never a tap) */
    uint64_t held_keys;           /* actions, from the keyboard and mouse */
    uint64_t held_pad;            /* actions, from the controller */
    uint64_t held;
    uint64_t edges;
    SDL_MouseButtonFlags state;
    float dx = 0.0f; /* (pixels, with a high-resolution mouse's fractions) */
    float dy = 0.0f;
    int gameplay = in_gameplay();
    InputsDown down;
    ButtonsUse use;
    HeldActions now_held;
    int action;
    int bit;

    set_blocked(port_overlay_holds_input()); /* (after this poll's events: a layer they opened or closed counts) */
    state = SDL_GetRelativeMouseState(&dx, &dy);
    if (pc.blocked) {
        pc.wheel = 0;
        pc.wheel_presses = (WheelPresses){0};
        pc.previous_buttons = 0;
        pc.run = 0;
        pc.toggles = (WalkToggles){0};
        pc.start = (StartPress){0};
        pc.pad_buttons = 0;
        return;
    }
    if (pc.focused) {
        for (bit = 1; bit <= 5; bit++) {
            if (state & SDL_BUTTON_MASK(bit)) {
                mouse |= 1u << bit;
            }
        }
    }
    /* what was held when the overlay closed does nothing until it is let go */
    if (pc.unblocked) {
        pc.swallowed |= mouse;
    }
    /* a button held when the mode changes does nothing until it is let go: a menu's confirmation does not become
       an attack */
    if (gameplay != pc.previous_gameplay) {
        pc.swallowed = mouse;
    }
    pc.swallowed &= mouse;
    mouse &= ~pc.swallowed;
    /* a click in play with the mouse let go takes it back, and does nothing else */
    if (gameplay && !pc.wants_capture && mouse != 0) {
        pc.wants_capture = 1;
        pc.swallowed |= mouse;
        mouse = 0;
    }
    if (gameplay) {
        pc.gameplay_ms = now;
    }
    /* out of play the mouse is let go (the cursor shown) only on a screen that takes pointing: a message
       (an item picked up, a sign read) keeps it held and the cursor hidden, its buttons still press. Let go
       only after a moment out of play, so a slow frame does not flash the cursor. */
    set_captured(pc.wants_capture && pc.focused &&
                 (gameplay || !port_menu_pointer_active() ||
                  (pc.captured && now - pc.gameplay_ms < RELEASE_AFTER_MS)));
    feed_menu_pointer(!gameplay && !pc.captured, mouse);
    if (!gameplay) {
        static const int menu_buttons[3] = {SDL_BUTTON_LEFT, SDL_BUTTON_RIGHT, SDL_BUTTON_MIDDLE};

        for (bit = 0; bit < 3; bit++) {
            /* (where a screen takes pointing the left button is the pointer's: port/include/port/menu_pointer.h) */
            if (menu_buttons[bit] == SDL_BUTTON_LEFT && port_menu_pointer_active()) {
                continue;
            }
            if ((mouse >> menu_buttons[bit] & 1u) && menu_mouse[bit] >= 0) {
                menu |= actions[menu_mouse[bit]].bit;
            }
        }
        /* the table's mouse buttons press in play, with the mouse captured; out of play only the side
           buttons (L1 / R1: a menu's pages) */
        mouse &= 1u << SDL_BUTTON_X1 | 1u << SDL_BUTTON_X2;
    } else if (!pc.captured) {
        mouse = 0;
    }
    mouse |= read_wheel();

    down = (InputsDown){keys, mouse, controller};
    use = buttons_use();
    now_held = held_actions(&down, use);
    pc.swallowed_actions |= changed_meaning(&down, use, now_held);
    held_keys = now_held.keys;
    held_pad = now_held.pad;
    held = held_keys | held_pad;
    if (pc.unblocked) {
        pc.swallowed_actions = held;
        pc.unblocked = 0;
    }
    if (use == BUTTONS_IN_PLAY) {
        pc.swallowed_actions |= start_pair_actions(controller);
    }
    pc.swallowed_actions &= held;
    held_keys &= ~pc.swallowed_actions;
    held_pad &= ~pc.swallowed_actions;
    if (menu_buttons_start(&pc.start, held_pad >> ACTION_START & 1u, now)) {
        held_pad |= (uint64_t)1 << ACTION_START;
    } else {
        held_pad &= ~((uint64_t)1 << ACTION_START);
    }
    held = held_keys | held_pad;
    for (action = 0; action < ACTION_HELD_COUNT; action++) {
        if (held_keys >> action & 1u) {
            pressed |= actions[action].bit;
        }
        if (held_pad >> action & 1u) {
            pad |= actions[action].bit;
        }
    }
    edges = held & ~pc.previous_actions;
    pc.previous_actions = held;
    for (action = ACTION_MOD_FIRST; action <= ACTION_MOD_LAST; action++) { /* the mods' keys (holyland_mod.h) */
        mod_held[action - ACTION_MOD_FIRST] = (held >> action & 1u) != 0;
        if (edges >> action & 1u) {
            mod_presses[action - ACTION_MOD_FIRST]++;
        }
    }
    walk_keys_toggle(&pc.toggles, in_play_at_any_speed() && pc.focused, edges >> ACTION_TOGGLE_RUN & 1u,
                     edges >> ACTION_AUTO_WALK & 1u, walks_back(held, pressed | pad, controller));
    walk_keys_run_to_rest(&pc.toggles, (edges & held_pad) >> ACTION_TOGGLE_RUN & 1u,
                          pc.toggles.forward || walks(held, pressed | pad, controller));
    if (edges & ((uint64_t)1 << ACTION_QUICK_LOAD | (uint64_t)1 << ACTION_GAME_LOAD)) {
        pc.toggles = (WalkToggles){0}; /* (a loaded game starts standing still) */
    }
    if (pc.toggles.forward) {
        held |= (uint64_t)1 << ACTION_LEFT_STICK_UP;
    }
    pc.run = pc.toggles.run || (held >> ACTION_RUN & 1u) != 0;
    pc.run_percent = pc.toggles.run ? RUN_PULL_FULL : run_held_percent(&down);
    pc.pad_buttons = pad;

    /* the PC's own keys */
    if (edges >> ACTION_QUICK_SAVE & 1u) {
        port_pad_record_note("save state (a replay does not take it)");
        port_state_request_save(0);
        port_player_ui_notice_follow(port_state_message, 2500);
    }
    if (edges >> ACTION_QUICK_LOAD & 1u) {
        port_pad_record_note("load state: a replay goes wrong from here");
        port_state_request_load(0);
        port_player_ui_notice_follow(port_state_message, 2500);
    }
    if (edges >> ACTION_GAME_SAVE & 1u) {
        port_pad_record_event("game_save", port_quick_slot());
        port_quick_request_save(port_quick_slot());
        port_player_ui_notice_follow(port_quick_message, 3000);
    }
    if (edges >> ACTION_GAME_LOAD & 1u) {
        port_pad_record_event("game_load", port_quick_slot());
        port_quick_request_load(port_quick_slot());
        port_player_ui_notice_follow(port_quick_message, 3000);
    }
    if (edges >> ACTION_GS_CAPTURE & 1u) {
        port_debug_request_gs_capture();
    }
    if (edges >> ACTION_STATE_DUMP & 1u) {
        port_debug_write_state_dump();
    }
    if (edges >> ACTION_AUDIO_TAIL & 1u) {
        port_debug_write_audio_tail();
    }
    if (edges >> ACTION_FLASH_RECORD & 1u) {
        port_pad_record_note("F8 (flash record)");
        port_debug_flash_record();
    }
    if (edges >> ACTION_MAP & 1u) {
        port_automap_set_full_open(!port_automap_full_open()); /* the automap mod; closed by the overlay */
    }
    if (port_automap.enabled && (edges >> ACTION_MINIMAP & 1u)) {
        port_automap.minimap = !port_automap.minimap;
        port_settings_changed();
    }
    if (edges >> ACTION_SHOW_FPS & 1u) {
        port_options.show_fps = !port_options.show_fps;
        port_settings.show_fps = port_options.show_fps;
        port_settings_changed();
    }
    if (edges >> ACTION_STATS_PANEL & 1u) {
        port_stats_toggle_panel();
    }
    if (edges >> ACTION_CINEMATIC_CAMERA & 1u) {
        port_pad_record_event("cinematic_camera", 0);
        port_cinematic_key_toggle(); /* taken by game/cinematic.c; no notice, so nothing lands in the shot */
    }
    port_cinematic_set_held((int)(held >> ACTION_FLY_UP & 1u) - (int)(held >> ACTION_FLY_DOWN & 1u), pc.run);
    for (action = 0; action < ACTION_COUNT; action++) {
        int key = hands_key_of(action);

        if (key >= 0 && (edges >> action & 1u)) {
            port_pad_record_event(port_hands_event_name(key), 0);
            port_hands_key(key); /* the hands mod: taken by game/hands.c */
        }
    }
    if (edges >> ACTION_CAPTURE_MOUSE & 1u) {
        if (gameplay) {
            pc.wants_capture = !pc.captured;
            set_captured(pc.wants_capture && pc.focused);
        }
    }

    axis[0] = action_axis(held, ACTION_RIGHT_STICK_LEFT, ACTION_RIGHT_STICK_RIGHT);
    axis[1] = action_axis(held, ACTION_RIGHT_STICK_UP, ACTION_RIGHT_STICK_DOWN);
    /* the walk keys are the game's walking buttons, not the left stick (port/include/port/walk_keys.h): the stick
       is left at rest, a controller's own; with instant WASD acceleration the stick at full throw, as before */
    walk = walk_keys_read((held >> ACTION_LEFT_STICK_UP & 1u ? WALK_KEY_FORWARD : 0u) |
                              (held >> ACTION_LEFT_STICK_DOWN & 1u ? WALK_KEY_BACK : 0u) |
                              (held >> ACTION_LEFT_STICK_LEFT & 1u ? WALK_KEY_LEFT : 0u) |
                              (held >> ACTION_LEFT_STICK_RIGHT & 1u ? WALK_KEY_RIGHT : 0u),
                          gameplay || pc.toggles.forward, port_walk_keys_buttons(), port_walk_keys_instant(), axis);

    if (gameplay && pc.captured) {
        pc.yaw += dx * RADIANS_PER_PIXEL * sensitivity;
        pc.pitch += (invert_y ? dy : -dy) * RADIANS_PER_PIXEL * sensitivity;
    } else if (!gameplay || diag_spin_rad_s() == 0.0) {
        pc.yaw = pc.pitch = 0.0;
    }
    lead_waiting();
    if (!gameplay) {
        pressed |= menu;
        if (pc.wheel > 0) {
            pc.wheel_until[0] = now + TAP_MS;
        } else if (pc.wheel < 0) {
            pc.wheel_until[1] = now + TAP_MS;
        }
    }
    pc.wheel = 0;
    if ((int32_t)(pc.wheel_until[0] - now) > 0) {
        pressed |= B_UP;
    }
    if ((int32_t)(pc.wheel_until[1] - now) > 0) {
        pressed |= B_DOWN;
    }

    /* a tap is held 100 ms, so a frame of the game's (two vblanks or more) sees it; the movement
       keys are not, so letting go of them stops at once */
    for (bit = 0; bit < 16; bit++) {
        unsigned int mask = 1u << bit;

        if ((TAP_BUTTONS & mask) && (pressed & mask) && !(pc.previous_buttons & mask)) {
            pc.tap_until[bit] = now + TAP_MS;
        }
        if (pc.focused && (int32_t)(pc.tap_until[bit] - now) > 0) {
            *buttons |= mask;
        }
    }
    pc.previous_buttons = pressed;
    pc.previous_gameplay = gameplay;
    update_cursor();
    *buttons |= pressed | pad | walk;
}
#endif
