/* PC controls (port/sdk/controls.c): the keyboard, the mouse and a game controller as the pad, all at once,
   by one table that can be rebound (the settings overlay). There is no layout to choose: the mouse is held and
   looks in play, is let go in the menus, and its cursor shows while it is the thing being used. */
#ifndef PORT_CONTROLS_H
#define PORT_CONTROLS_H

#include <stddef.h>

/* Called by the game where the player's frame applies the turn and look (Player_Move), whether the
   player is in control (`gameplay`). Gives the mouse's turn and look since the last call, in
   radians, and returns 1; returns 0 and changes nothing when mouse look is off, the mouse is not
   captured, the player is not in control, or a pad script is playing (so runs stay deterministic).
   A pad script recorded with mouse look (--record-input) gives back the recorded turns instead. */
int port_mouse_look(int gameplay, float *yaw, float *pitch);
/* (port/sdk/libpad.c) the game read the first controller: once a frame in play, before port_mouse_look; also in
   menus, which do not call that */
void port_controls_game_read_pad(void);

/* 1 while the mouse is what turns the view: it has turned it (port_mouse_look gave a turn, a pad script's recorded
   turns too) since a game controller's last button or stick; 0 from the start until then. Keys change nothing, so
   a mouse player standing still keeps it. Read by port_attack_tracking_scale's Auto. */
int port_mouse_turning(void);

/* Called by the game (Player_Update) with the pad's held buttons and the action button's bit (the
   game's button for running and for using what is in front). The action bit of `held` becomes whether the
   player runs: Run held (on the keyboard, or a controller button bound to it), or the controller's action button
   held, as on the PS2. So the keyboard's action key only uses things (pressed is the game's own). A pad script
   gives what its recording held (run=), or nothing (`held` as it is: the action button runs). */
unsigned int port_controls_run_held(unsigned int held, unsigned int action_bit);
int port_controls_run_state(void); /* running (1) or not (0); -1 under a pad script */

/* How much of the run is asked for while running, in percent (port/include/port/run_pull.h): 100 but for a trigger bound
   to Run and part pulled; under a pad script, what its recording held (pull=). */
int port_controls_run_percent(void);
/* (Player_Move) The top speed's multiplier while running, `full` being the game's own */
float port_controls_run_speed(float full);
/* (Player_Update) What running takes from the power and magic gauges this frame, `full` being the game's own */
int port_controls_run_drain(int full);

/* ---- Recording and replaying the PC's controls (port/sdk/libpad.c, --record-input and --input) ---- */
int port_pad_script_run(void);                      /* the script's run= at this vblank; -1 none */
int port_pad_script_pull(void);                     /* the script's pull= at this vblank, percent; -1 none */
int port_pad_replay_look(float *yaw, float *pitch); /* the recorded turn of this call (1) or none (0); -1 no turns */
void port_pad_record_look(float yaw, float pitch);  /* (recording) a turn port_mouse_look gave */
void port_pad_record_event(const char *name, int slot); /* (recording) a PC key the game sees */
void port_pad_record_note(const char *note);        /* (recording) a comment at this vblank */

void port_controls_init(void);

/* What the player used last, for the buttons the menus show with --glyphs auto (main thread): the keyboard or mouse
   until a controller is used, or one is plugged in before anything is pressed */
typedef enum { PORT_DEVICE_KEYS, PORT_DEVICE_PLAYSTATION_PAD, PORT_DEVICE_GAMECUBE_PAD, PORT_DEVICE_WII_REMOTE,
               PORT_DEVICE_OTHER_PAD } PortDevice;
PortDevice port_controls_device(void);

/* ---- What can be bound ------------------------------------------------------------------------ */
typedef enum {
    ACTION_UP,
    ACTION_DOWN,
    ACTION_LEFT,
    ACTION_RIGHT,
    ACTION_CROSS,
    ACTION_CIRCLE,
    ACTION_SQUARE,
    ACTION_TRIANGLE,
    ACTION_L1,
    ACTION_R1,
    ACTION_L2,
    ACTION_R2,
    ACTION_L3,
    ACTION_R3,
    ACTION_START,
    ACTION_SELECT,
    ACTION_LEFT_STICK_UP,
    ACTION_LEFT_STICK_DOWN,
    ACTION_LEFT_STICK_LEFT,
    ACTION_LEFT_STICK_RIGHT,
    ACTION_RIGHT_STICK_UP,
    ACTION_RIGHT_STICK_DOWN,
    ACTION_RIGHT_STICK_LEFT,
    ACTION_RIGHT_STICK_RIGHT,
    ACTION_RUN,           /* running apart from the action button (port_controls_run_held) */
    ACTION_TOGGLE_RUN,
    ACTION_AUTO_WALK,
    ACTION_CAPTURE_MOUSE, /* let the mouse go in play, or take it back (unbound by default) */
    ACTION_QUICK_SAVE,    /* save states (port/include/port/savestate.h), the quick slot: F5, F7 */
    ACTION_QUICK_LOAD,
    ACTION_GAME_SAVE,     /* quick saves (port/include/port/quicksave.h), any build: F2, F4 */
    ACTION_GAME_LOAD,
    ACTION_GS_CAPTURE,    /* the debugging tools (port/include/port/debug.h): F9, F10, F12 */
    ACTION_STATE_DUMP,
    ACTION_AUDIO_TAIL,
    ACTION_FLASH_RECORD,  /* the flash recorder (port/include/port/debug.h): F8 */
    ACTION_SHOW_FPS,      /* the frame-rate counter shown or hidden (port_options.show_fps): F3 */
    ACTION_STATS_PANEL,   /* the extended stats mod's panel shown or hidden (port/include/port/stats.h): F6 */
    ACTION_MAP,           /* the automap mod: the full map opened or closed (port/include/port/automap.h): M */
    ACTION_MINIMAP,       /* its minimap shown or hidden: N */
    ACTION_PLAYER_MENU,   /* the player menu, beside F1, L3 + R3 and Start + Select: a PlayStation controller's touchpad. Taken from the
                             events (port_controls_event_presses), as the menu open holds the input */
    ACTION_WEAPON_SWAP,   /* the hands mod (port/include/port/hands.h): the other weapon; its d-pad is the hands' in play */
    ACTION_SPELL_SWAP,    /* the other spell */
    ACTION_HOTKEY_NEXT,   /* the next hotkey that holds something */
    ACTION_HOTKEY_PREVIOUS,
    ACTION_CINEMATIC_CAMERA, /* the cinematic camera cheat (port/include/port/cinematic.h): fly or land: V, the pad's
                                spare button (a DualSense's mute key) */
    ACTION_FLY_UP,           /* flying: rise and sink */
    ACTION_FLY_DOWN,
    ACTION_MOD_FIRST,        /* the mods' keys (mod.json's "keys"): given out at start (port_controls_mod_action) */
    ACTION_MOD_LAST = ACTION_MOD_FIRST + 15,
    ACTION_MENU_CONFIRM, /* the menus' own buttons, empty by default (port/include/port/menu_buttons.h): each presses the
                            PS2 button it stands for and is never held itself, so it has no bit of a uint64_t */
    ACTION_MENU_BACK,
    ACTION_MENU_SQUARE,
    ACTION_MENU_TRIANGLE,
    ACTION_MENU_PREVIOUS_PAGE,
    ACTION_MENU_NEXT_PAGE,
    ACTION_COUNT
} PortAction;
#define ACTION_HELD_COUNT ACTION_MENU_CONFIRM /* those before it can be held */

/* Each action has four slots: two keys or mouse buttons, and two controller buttons (a button, a trigger or an extra
   button), so one action can sit on two keys and two buttons at once */
#define BINDING_SLOTS 4
#define BINDING_PAD_SLOT 2

/* A binding is a kind and SDL's code for the input */
#define BINDING_NONE 0
#define BINDING_KEY 0x10000     /* | SDL_Scancode */
#define BINDING_MOUSE 0x20000   /* | SDL's mouse button: 1 left, 2 middle, 3 right, 4 and 5 the side ones; or a
                                   MOUSE_WHEEL_ direction */
#define BINDING_PAD 0x30000     /* | SDL_GamepadButton */
#define BINDING_TRIGGER 0x40000 /* | SDL_GamepadAxis: the two triggers */
#define BINDING_JOY 0x50000     /* | a joystick button SDL's mapping does not give a gamepad button: a paddle, an
                                   extra button of a controller the mapping does not name */
/* The wheel's directions beside SDL's mouse buttons: a notch is a press (port/include/port/wheel_presses.h), in play
   only, as elsewhere the wheel moves the menus' cursor. Numbers no button bound has, that fit a mask of buttons. */
#define MOUSE_WHEEL_UP 30
#define MOUSE_WHEEL_DOWN 31
#define BINDING_KIND(b) ((b) & 0x7FFF0000)
#define BINDING_CODE(b) ((b) & 0xFFFF)

/* The bindings are kept as on a Western PS2. With Japanese buttons (port_controls_japanese_buttons) the controller's
   bottom and right face buttons are each other's, everywhere at once: the binding as the controller has it, and back
   (any other binding, and every one with Western buttons, is itself). */
int port_controls_on_controller(int binding);
/* The event presses (down, no repeat) one of the action's keys, mouse buttons, controller buttons or triggers, or turns
   the wheel its way in play (over a menu or the map the wheel is theirs, to scroll and zoom). For the
   event last given to port_controls_event, which sees a trigger go down. */
int port_controls_event_presses(const void *sdl_event, int action);
const char *port_controls_action_label(int action); /* "Cross", "Left stick up", "Quick save" */
const char *port_controls_action_id(int action);    /* "cross", "left_stick_up": settings.json's names */
int port_controls_action_used(int action); /* the action means something (its mod is on) */
/* The buttons do now what they do in the game's menus, not in play (port/include/port/menu_buttons.h) */
int port_controls_in_menus(void);

/* The event presses, in the menus the PC draws, this row of the menus' own buttons (ACTION_MENU_...), or -1: the row's
   bindings, or its usual controller button while it has none (port/include/port/menu_buttons.h). Not a mouse button's
   or the wheel's: those are the pointer's. For the event last given to port_controls_event. */
int port_controls_menu_row_pressed(const void *sdl_event);
/* The controller binding that presses the row there, as the controller has it: for its picture */
int port_controls_menu_row_button(int row);
/* The action whose keys press the PS2 button `action` in the game's menus, for the hints (the row, once it has a key) */
int port_controls_menu_keys_of(int action);
/* A mod's key: the action `action` (ACTION_MOD_FIRST ...) named id ("mod.kf4-journal.open"), labelled, bound by
   default to `binding` (port_controls_binding_parse's form, "key:B"; NULL none) */
void port_controls_mod_action(int action, const char *id, const char *label, const char *binding);
/* whether a mod's key is in use (its mod is applied): its row shown on Key Bindings */
void port_controls_mod_action_used(int action, int used);
/* a mod's key: presses since the last call, and whether held now */
int port_controls_mod_presses(int action);
int port_controls_mod_held(int action);
/* The action that is a PS2 button, by libpad's bit; -1: none */
int port_controls_action_of_button(unsigned int bit);
int port_controls_binding(int action, int slot);
void port_controls_bind(int action, int slot, int binding);
int port_controls_is_default(int action);
/* Takes away those of the action's default bindings that another action has: an action new in this version leaves a key
   the player gave to something else alone. Nothing when the player has bound the action. */
void port_controls_give_way(int action);
void port_controls_reset(void); /* the defaults, mouse included */
/* Fills the controller's slots of every action from a ControllerPreset (port/include/port/controller_presets.h; the
   mods' keys are left alone), and the trigger press point. Keys, the mouse, the layout and twin-stick stay. */
void port_controls_apply_preset(int preset);
/* The preset the controller's slots are now, or -1: the player's own */
int port_controls_preset(void);
/* For people ("Space", "Mouse left", "Pad A") and for settings.json ("key:Space", "mouse:left",
   "mouse:wheel_up", "pad:a", "trigger:lefttrigger"); 0 when the text is no binding. */
void port_controls_binding_label(int binding, char *out, size_t size);
/* The controller button that presses an action in the game's menus, as their hints show it: a face button
   (SDL's south: cross, A), a shoulder, a trigger, or PORT_PAD_OTHER (unbound, the d-pad, a stick's press) */
typedef enum {
    PORT_PAD_SOUTH,
    PORT_PAD_EAST,
    PORT_PAD_WEST,
    PORT_PAD_NORTH,
    PORT_PAD_LEFT_SHOULDER,
    PORT_PAD_RIGHT_SHOULDER,
    PORT_PAD_LEFT_TRIGGER,
    PORT_PAD_RIGHT_TRIGGER,
    PORT_PAD_OTHER
} PortPadButton;
PortPadButton port_controls_pad_button(int action);
void port_controls_binding_text(int binding, char *out, size_t size);
int port_controls_binding_parse(const char *text, int *binding);

/* The pad button each mouse button (0 left, 1 right, 2 middle) presses outside play, an ACTION_ of the face
   buttons and d-pad (-1: none) */
int port_controls_menu_mouse(int button);
void port_controls_set_menu_mouse(int button, int action);
/* Mouse look: a multiple of 0.15 degrees a pixel, and whether up and down are swapped */
double port_controls_mouse_sensitivity(void);
int port_controls_mouse_invert(void);
void port_controls_set_mouse(double sensitivity, int invert_y);
/* Instant mouse look (port/include/port/mouse_lead.h): the pictures between show the mouse's turn by the vblank
   it is read. Off by default. */
int port_controls_mouse_lead(void);
void port_controls_set_mouse_lead(int on);
/* The controller's layout in play, a ControllerLayout (port/include/port/controller_layouts.h): Original by default.
   Setting it changes nothing else (the player menu turns twin-stick on with a modern one). */
int port_controls_layout(void);
void port_controls_set_layout(int layout);
/* Japanese buttons: on a controller Circle (B) confirms and acts, Cross (A) backs out and opens the game's menu, in
   play, the game's menus and the player menu. Off by default. */
int port_controls_japanese_buttons(void);
void port_controls_set_japanese_buttons(int on);
/* How far a trigger bound as a button (LT, RT) is pulled before it presses, in percent of its travel: 50 by
   default, as before 2026-12. Not for Run, which goes by the pull (port/include/port/run_pull.h). */
#define PORT_TRIGGER_PRESS_MIN 5
#define PORT_TRIGGER_PRESS_MAX 95
#define PORT_TRIGGER_PRESS_DEFAULT 50
int port_controls_trigger_press(void);
void port_controls_set_trigger_press(int percent);

/* Rebinding: the next key, mouse button, turn of the wheel or controller button pressed goes into the slot. F1 or five
   seconds cancel, Delete clears it. */
void port_controls_listen(int action, int slot);
int port_controls_listening(int *action, int *slot);
void port_controls_listen_cancel(void);

/* The port's side (port/sdk/libpad.c, port/platform/video.c, port/overlay) */
int port_controls_event(const void *sdl_event); /* 1: the event was taken (rebinding) */
/* Once a vblank: the keyboard, mouse and controller into libpad's buttons and sticks (rx, ry, lx, ly) */
void port_controls_read(unsigned int *buttons, int axis[4], void *sdl_controller);
/* (the game's thread) Between vblanks, as it waits and works: the mouse's motion read now for instant mouse look's
   readings (port/include/port/mouse_lead.h), at most every half millisecond; nothing outside play */
void port_controls_sample_mouse(void);
/* (the game's thread) The seconds a wait may sleep before the mouse is due to be read again: long when nothing can be
   read (outside play, instant mouse look off), a few milliseconds while a controller is played with */
double port_controls_mouse_rest_s(void);
/* (While a layer over the game holds the input, port_overlay_holds_input, the game gets nothing, and what is held when
   the last one closes is ignored until let go: port_controls_read asks at each vblank, the one place that decides.) */

#endif
