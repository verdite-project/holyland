/* A Wii Remote and Nunchuk played with: port/include/port/wii_remote.h */
#include <stdatomic.h>

#include "port/wii_pointer.h"
#include "port/wii_remote.h"
#include "port/wii_swing.h"

static WiiSwingSensitivity swing = WII_SWING_NORMAL;
static int calm_percent = WII_CALM_DEFAULT;
static WiiBarPlace bar = WII_BAR_BELOW;

int port_wii_swing(void) {
    return swing;
}

void port_wii_set_swing(int sensitivity) {
    swing = sensitivity >= 0 && sensitivity < WII_SWING_SENSITIVITY_COUNT ? (WiiSwingSensitivity)sensitivity
                                                                         : WII_SWING_NORMAL;
}

int port_wii_calm_zone(void) {
    return calm_percent;
}

void port_wii_set_calm_zone(int percent) {
    calm_percent = percent < WII_CALM_MIN ? WII_CALM_MIN : percent > WII_CALM_MAX ? WII_CALM_MAX : percent;
}

int port_wii_bar_above(void) {
    return bar == WII_BAR_ABOVE;
}

void port_wii_set_bar_above(int above) {
    bar = above ? WII_BAR_ABOVE : WII_BAR_BELOW;
}

#ifdef KF4_HAVE_SDL
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>

#include "port/controls.h"
#include "port/menu_pointer.h"
#include "port/overlay.h"
#include "port/own_text.h"
#include "port/platform.h"
#include "port/player_ui.h"
#include "port/present_vk.h"
#include "port/wii_link.h"

/* The places it can be pointed at besides play */
typedef enum { POINTS_AT_NOTHING, POINTS_AT_VIEW, POINTS_AT_GAME_MENU, POINTS_AT_LAYER } PointsAt;

static struct {
    SDL_JoystickID id; /* 0: no remote */
    SDL_Joystick *joystick;
    WiiState state;
    PointsAt points_at;
    int clicking;          /* A is down as a click, until it is let go */
    int a_down;
    int put_away;          /* the arrow, by the d-pad */
    WiiPlace put_away_at;
    float mouse_x, mouse_y; /* the last mouse event's, in the window's units */
} wii;
static _Atomic int mark; /* a PointerMark */

#define BACK_AFTER 0.08f /* the arrow put away is back when the hand has moved this far */

static const struct {
    uint32_t wii;
    SDL_GamepadButton pad;
} buttons[] = {
    {WII_BUTTON_B, SDL_GAMEPAD_BUTTON_EAST},         {WII_BUTTON_ONE, SDL_GAMEPAD_BUTTON_WEST},
    {WII_BUTTON_TWO, SDL_GAMEPAD_BUTTON_NORTH},      {WII_BUTTON_MINUS, SDL_GAMEPAD_BUTTON_BACK},
    {WII_BUTTON_PLUS, SDL_GAMEPAD_BUTTON_START},     {WII_BUTTON_HOME, SDL_GAMEPAD_BUTTON_GUIDE},
    {WII_BUTTON_UP, SDL_GAMEPAD_BUTTON_DPAD_UP},     {WII_BUTTON_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
    {WII_BUTTON_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {WII_BUTTON_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
};
#define DPAD (WII_BUTTON_UP | WII_BUTTON_DOWN | WII_BUTTON_LEFT | WII_BUTTON_RIGHT)

/* ---- The gamepad -------------------------------------------------------------------------------- */
static bool SDLCALL rumble(void *unused, Uint16 low, Uint16 high) {
    (void)unused;
    wii_link_rumble(low > 0x3000 || high > 0x3000); /* (one motor, on or off) */
    return true;
}

static uint32_t button_mask(void) {
    uint32_t mask = 1u << SDL_GAMEPAD_BUTTON_SOUTH | 1u << SDL_GAMEPAD_BUTTON_LEFT_SHOULDER |
                    1u << SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER | 1u << SDL_GAMEPAD_BUTTON_MISC2;

    for (size_t i = 0; i < SDL_arraysize(buttons); i++) {
        mask |= 1u << buttons[i].pad;
    }
    return mask;
}

/* SDL numbers a virtual gamepad's buttons by those it has, in its own order with no gaps */
static Uint16 button_index(SDL_GamepadButton button) {
    const uint32_t before = button_mask() & ((1u << button) - 1);
    Uint16 count = 0;

    for (uint32_t left = before; left != 0; left &= left - 1) {
        count++;
    }
    return count;
}

static void connect(void) {
    SDL_VirtualJoystickDesc desc;

    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.vendor_id = 0x057E;
    desc.product_id = 0x0306;
    desc.naxes = 4;
    desc.axis_mask = 0xF;
    desc.nbuttons = button_index(SDL_GAMEPAD_BUTTON_COUNT);
    desc.button_mask = button_mask();
    desc.name = "Wii Remote";
    desc.Rumble = rumble;
    wii.id = SDL_AttachVirtualJoystick(&desc);
    wii.joystick = wii.id != 0 ? SDL_OpenJoystick(wii.id) : NULL;
    if (wii.joystick == NULL) {
        fprintf(stderr, "[port] Wii Remote: SDL: %s\n", SDL_GetError());
    }
}

static void disconnect(void) {
    if (wii.joystick != NULL) {
        SDL_CloseJoystick(wii.joystick);
    }
    if (wii.id != 0) {
        SDL_DetachVirtualJoystick(wii.id);
    }
    wii.id = 0;
    wii.joystick = NULL;
}

static Sint16 axis_value(float way) {
    return (Sint16)lroundf((way < -1 ? -1 : way > 1 ? 1 : way) * 32767);
}

static void press(SDL_GamepadButton button, int down) {
    SDL_SetJoystickVirtualButton(wii.joystick, button_index(button), down != 0);
}

static void send_to_gamepad(void) {
    const WiiState *s = &wii.state;
    const WiiPlace none = {0, 0}, turn = wii.points_at == POINTS_AT_VIEW ? wii_pointer_stick(&s->pointer, calm_percent) : none;

    press(SDL_GAMEPAD_BUTTON_SOUTH, wii.a_down && !wii.clicking);
    press(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, s->c);
    press(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, s->z);
    press(SDL_GAMEPAD_BUTTON_MISC2, s->swing);
    for (size_t i = 0; i < SDL_arraysize(buttons); i++) {
        press(buttons[i].pad, (s->buttons & buttons[i].wii) != 0);
    }
    SDL_SetJoystickVirtualAxis(wii.joystick, SDL_GAMEPAD_AXIS_LEFTX, axis_value(s->stick_x));
    SDL_SetJoystickVirtualAxis(wii.joystick, SDL_GAMEPAD_AXIS_LEFTY, axis_value(-s->stick_y));
    SDL_SetJoystickVirtualAxis(wii.joystick, SDL_GAMEPAD_AXIS_RIGHTX, axis_value(turn.x));
    SDL_SetJoystickVirtualAxis(wii.joystick, SDL_GAMEPAD_AXIS_RIGHTY, axis_value(turn.y));
}

/* ---- The pointer -------------------------------------------------------------------------------- */
/* SDL keeps a controller's buttons from a window without the focus: the pointer keeps to the same */
static int window_has_focus(void) {
    SDL_Window *window = port_video_window();

    return window == NULL || (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

static PointsAt what_it_points_at(void) {
    if (!window_has_focus() || port_controls_device() != PORT_DEVICE_WII_REMOTE || !wii.state.pointer.shown) {
        return POINTS_AT_NOTHING;
    }
    if (port_overlay_holds_input()) {
        return POINTS_AT_LAYER;
    }
    if (!port_controls_in_menus()) {
        return POINTS_AT_VIEW;
    }
    return port_menu_pointer_active() ? POINTS_AT_GAME_MENU : POINTS_AT_NOTHING;
}

static int arrow_shown(void) {
    return !wii.put_away && (wii.points_at == POINTS_AT_LAYER || wii.points_at == POINTS_AT_GAME_MENU);
}

/* The d-pad puts the arrow away: a hand at rest would else take the cursor back from it */
static void put_arrow_away(void) {
    const WiiPlace at = wii.state.pointer.place;

    if (wii.state.buttons & DPAD) {
        wii.put_away = 1;
        wii.put_away_at = at;
    } else if (wii.put_away && hypotf(at.x - wii.put_away_at.x, at.y - wii.put_away_at.y) > BACK_AFTER) {
        wii.put_away = 0;
    }
}

static float part_of(float way) {
    return (way + 1) / 2;
}

static void mouse_event(SDL_EventType type) {
    SDL_Event event = {0};
    SDL_Window *window = port_video_window();

    event.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) {
        event.motion.timestamp = SDL_GetTicksNS();
        event.motion.windowID = SDL_GetWindowID(window);
        event.motion.which = WII_REMOTE_MOUSE;
        event.motion.x = wii.mouse_x;
        event.motion.y = wii.mouse_y;
        event.motion.xrel = 1; /* (it has moved) */
    } else {
        event.button.timestamp = SDL_GetTicksNS();
        event.button.windowID = SDL_GetWindowID(window);
        event.button.which = WII_REMOTE_MOUSE;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.clicks = 1;
        event.button.x = wii.mouse_x;
        event.button.y = wii.mouse_y;
    }
    port_overlay_event(&event);
}

/* The arrow as the mouse of the menus over the game */
static void move_mouse(void) {
    int width = 0, height = 0;
    float x, y;

    if (!arrow_shown() || wii.points_at != POINTS_AT_LAYER || port_video_window() == NULL) {
        return;
    }
    SDL_GetWindowSize(port_video_window(), &width, &height);
    x = part_of(wii.state.pointer.place.x) * (float)width;
    y = part_of(wii.state.pointer.place.y) * (float)height;
    if (fabsf(x - wii.mouse_x) >= 0.5f || fabsf(y - wii.mouse_y) >= 0.5f) {
        wii.mouse_x = x;
        wii.mouse_y = y;
        mouse_event(SDL_EVENT_MOUSE_MOTION);
    }
}

/* Whether A would click something, rather than confirm */
static int on_something(void) {
    if (!arrow_shown()) {
        return 0;
    }
    return wii.points_at == POINTS_AT_LAYER ? !port_player_ui_open() || port_player_ui_points_at_something()
                                            : port_menu_pointer_on_line();
}

static void read_a(void) {
    const int down = (wii.state.buttons & WII_BUTTON_A) != 0;

    if (down && !wii.a_down) {
        wii.clicking = on_something();
        if (wii.clicking && wii.points_at == POINTS_AT_LAYER) {
            mouse_event(SDL_EVENT_MOUSE_BUTTON_DOWN);
        }
    } else if (!down && wii.a_down && wii.clicking) {
        mouse_event(SDL_EVENT_MOUSE_BUTTON_UP); /* (nothing to a layer that has closed since) */
        wii.clicking = 0;
    }
    wii.a_down = down;
}

/* A word about a missing Nunchuk, each time there comes to be none */
static void mind_nunchuk(void) {
    static int said;

    if (wii.state.nunchuk) {
        said = 0;
    } else if (!said) {
        said = 1;
        port_player_ui_notice(port_own_text("Plug a Nunchuk into the Wii Remote to walk."), 5000);
    }
}

/* ---- The port's side ---------------------------------------------------------------------------- */
void port_wii_remote_start(void) {
    wii_link_start();
}

void port_wii_remote_poll(void) {
    const WiiLinkSettings settings = {swing, bar};

    wii_link_find();
    wii_link_set(settings);
    wii.state = wii_link_look();
    if (wii.state.connected && wii.id == 0) {
        connect();
    } else if (!wii.state.connected && wii.id != 0) {
        disconnect();
        wii.a_down = wii.clicking = wii.put_away = 0;
    }
    if (wii.joystick == NULL) {
        wii.points_at = POINTS_AT_NOTHING;
        atomic_store(&mark, POINTER_MARK_NONE);
        return;
    }
    mind_nunchuk();
    wii.points_at = what_it_points_at();
    put_arrow_away();
    move_mouse();
    read_a();
    send_to_gamepad();
    atomic_store(&mark, wii.points_at == POINTS_AT_VIEW ? POINTER_MARK_RETICLE
                        : arrow_shown()                 ? POINTER_MARK_ARROW
                                                        : POINTER_MARK_NONE);
}

int port_wii_remote_is(uint32_t joystick) {
    return wii.id != 0 && joystick == wii.id;
}

int port_wii_remote_connected(void) {
    return wii.id != 0;
}

int port_wii_remote_arrow(double *x, double *y, int *clicking) {
    if (!arrow_shown() || wii.points_at != POINTS_AT_GAME_MENU) {
        return 0;
    }
    *x = (double)part_of(wii.state.pointer.place.x);
    *y = (double)part_of(wii.state.pointer.place.y);
    *clicking = wii.clicking;
    return 1;
}

int port_wii_remote_aim(float *x, float *y) {
    int width = 0, height = 0, place_x, place_y, place_width, place_height;

    if (wii.points_at != POINTS_AT_VIEW || port_video_window() == NULL) {
        return 0;
    }
    SDL_GetWindowSize(port_video_window(), &width, &height);
    port_video_fit(width, height, &place_x, &place_y, &place_width, &place_height);
    if (place_width <= 0 || place_height <= 0) {
        return 0;
    }
    *x = (part_of(wii.state.pointer.place.x) * (float)width - (float)place_x) / (float)place_width;
    *y = (part_of(wii.state.pointer.place.y) * (float)height - (float)place_y) / (float)place_height;
    *x = *x < 0 ? 0 : *x > 1 ? 1 : *x; /* (pointed past the picture: its edge) */
    *y = *y < 0 ? 0 : *y > 1 ? 1 : *y;
    return 1;
}

PointerMark port_wii_remote_mark(float *x, float *y) {
    const PointerMark drawn = (PointerMark)atomic_load(&mark);
    WiiPlace place;

    if (drawn == POINTER_MARK_NONE || !wii_link_pointer(&place)) {
        return POINTER_MARK_NONE;
    }
    *x = part_of(place.x);
    *y = part_of(place.y);
    return drawn;
}
#else
void port_wii_remote_start(void) {
}
void port_wii_remote_poll(void) {
}
int port_wii_remote_is(uint32_t joystick) {
    (void)joystick;
    return 0;
}
int port_wii_remote_connected(void) {
    return 0;
}
int port_wii_remote_arrow(double *x, double *y, int *clicking) {
    (void)x, (void)y, (void)clicking;
    return 0;
}
int port_wii_remote_aim(float *x, float *y) {
    (void)x, (void)y;
    return 0;
}
PointerMark port_wii_remote_mark(float *x, float *y) {
    (void)x, (void)y;
    return POINTER_MARK_NONE;
}
#endif
