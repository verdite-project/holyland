/* A Wii Remote and Nunchuk played with: port/include/port/wii_remote.h */
#include <stdatomic.h>

#include "port/wii_pointer.h"
#include "port/wii_remote.h"
#include "port/wii_swing.h"

static WiiSwingSensitivity swing = WII_SWING_NORMAL;
static int calm_percent = WII_CALM_DEFAULT;
static WiiBarPlace bar = WII_BAR_BELOW;
static _Atomic int speaker_percent = WII_SPEAKER_VOLUME_DEFAULT;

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

int port_wii_speaker_volume(void) {
    return atomic_load(&speaker_percent);
}

void port_wii_set_speaker_volume(int percent) {
    atomic_store(&speaker_percent, percent < 0 ? 0 : percent > 100 ? 100 : percent);
}

#ifdef KF4_HAVE_SDL
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>

#include "port/controls.h"
#include "port/overlay.h"
#include "port/own_text.h"
#include "port/platform.h"
#include "port/player_ui.h"
#include "port/present_vk.h"
#include "port/wii_link.h"
#include "port/wii_speaker.h"

static struct {
    SDL_JoystickID id; /* 0: no remote */
    SDL_Joystick *joystick;
    WiiState state;
    int turns_view; /* the pointer is play's now */
} wii;
static _Atomic int reticle_shown;
static _Atomic float turn_x, turn_y;
static WiiLoudness speaker_loudness; /* (port_wii_speaker_play's, under the audio lock) */

#define REMOTE_SWING SDL_GAMEPAD_BUTTON_MISC2
#define NUNCHUK_SWING SDL_GAMEPAD_BUTTON_MISC5 /* (3 and 4 are a GameCube's trigger clicks) */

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

/* ---- The gamepad -------------------------------------------------------------------------------- */
static bool SDLCALL rumble(void *unused, Uint16 low, Uint16 high) {
    (void)unused;
    wii_link_rumble(low > 0x3000 || high > 0x3000); /* (one motor, on or off) */
    return true;
}

static uint32_t button_mask(void) {
    uint32_t mask = 1u << SDL_GAMEPAD_BUTTON_SOUTH | 1u << SDL_GAMEPAD_BUTTON_LEFT_SHOULDER |
                    1u << SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER | 1u << REMOTE_SWING | 1u << NUNCHUK_SWING;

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
    const WiiPlace none = {0, 0}, turn = wii.turns_view ? wii_pointer_stick(&s->pointer, calm_percent) : none;

    press(SDL_GAMEPAD_BUTTON_SOUTH, (s->buttons & WII_BUTTON_A) != 0);
    press(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, s->c);
    press(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, s->z);
    press(REMOTE_SWING, s->swing);
    press(NUNCHUK_SWING, s->nunchuk_swing);
    for (size_t i = 0; i < SDL_arraysize(buttons); i++) {
        press(buttons[i].pad, (s->buttons & buttons[i].wii) != 0);
    }
    SDL_SetJoystickVirtualAxis(wii.joystick, SDL_GAMEPAD_AXIS_LEFTX, axis_value(s->stick_x));
    SDL_SetJoystickVirtualAxis(wii.joystick, SDL_GAMEPAD_AXIS_LEFTY, axis_value(-s->stick_y));
    SDL_SetJoystickVirtualAxis(wii.joystick, SDL_GAMEPAD_AXIS_RIGHTX, axis_value(turn.x));
    SDL_SetJoystickVirtualAxis(wii.joystick, SDL_GAMEPAD_AXIS_RIGHTY, axis_value(turn.y));
    atomic_store(&turn_x, turn.x);
    atomic_store(&turn_y, turn.y);
}

/* ---- The pointer -------------------------------------------------------------------------------- */
/* SDL keeps a controller's buttons from a window without the focus: the pointer keeps to the same */
static int window_has_focus(void) {
    SDL_Window *window = port_video_window();

    return window == NULL || (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

static int pointer_turns_view(void) {
    return window_has_focus() && port_controls_device() == PORT_DEVICE_WII_REMOTE && wii.state.pointer.shown &&
           !port_overlay_holds_input() && !port_controls_in_menus();
}

static float part_of(float way) {
    return (way + 1) / 2;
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

/* Whether any action has a swing of the remote */
static int remote_swing_bound(void) {
    for (int action = 0; action < ACTION_COUNT; action++) {
        for (int slot = BINDING_PAD_SLOT; slot < BINDING_SLOTS; slot++) {
            if (port_controls_binding(action, slot) == (BINDING_PAD | REMOTE_SWING)) {
                return 1;
            }
        }
    }
    return 0;
}

/* ---- The port's side ---------------------------------------------------------------------------- */
void port_wii_remote_start(void) {
    wii_link_start();
}

void port_wii_remote_poll(void) {
    const WiiLinkSettings settings = {.swing = swing, .remote_swings = remote_swing_bound(), .bar = bar};

    wii_link_find();
    wii_link_set(settings);
    wii.state = wii_link_look();
    if (wii.state.connected && wii.id == 0) {
        connect();
    } else if (!wii.state.connected && wii.id != 0) {
        disconnect();
    }
    if (wii.joystick == NULL) {
        wii.turns_view = 0;
        atomic_store(&reticle_shown, 0);
        return;
    }
    mind_nunchuk();
    wii.turns_view = pointer_turns_view();
    send_to_gamepad();
    atomic_store(&reticle_shown, wii.turns_view);
}

int port_wii_remote_is(uint32_t joystick) {
    return wii.id != 0 && joystick == wii.id;
}

int port_wii_remote_connected(void) {
    return wii.id != 0;
}

int port_wii_remote_aim(float *x, float *y) {
    int width = 0, height = 0, place_x, place_y, place_width, place_height;

    if (!wii.turns_view || port_video_window() == NULL) {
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

int port_wii_remote_reticle(float *x, float *y) {
    WiiPlace place;

    if (!atomic_load(&reticle_shown) || !wii_link_pointer(&place)) {
        return 0;
    }
    *x = part_of(place.x);
    *y = part_of(place.y);
    return 1;
}

int port_wii_speaker_listens(void) {
    return port_wii_speaker_volume() > 0 && wii_link_speaker_on();
}

void port_wii_speaker_play(const int16_t *samples, int count) {
    const int percent = port_wii_speaker_volume();

    for (int i = 0; i < count;) {
        int16_t scaled[64];
        int n = 0;

        for (; n < (int)SDL_arraysize(scaled) && i < count; n++, i++) {
            scaled[n] = (int16_t)(wii_speaker_louder(&speaker_loudness, samples[i]) * percent / 100);
        }
        wii_link_speak(scaled, (size_t)n);
    }
}

void port_wii_remote_turn(float *x, float *y) {
    *x = atomic_load(&turn_x);
    *y = atomic_load(&turn_y);
}
#else
int port_wii_speaker_listens(void) {
    return 0;
}
void port_wii_speaker_play(const int16_t *samples, int count) {
    (void)samples, (void)count;
}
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
int port_wii_remote_aim(float *x, float *y) {
    (void)x, (void)y;
    return 0;
}
int port_wii_remote_reticle(float *x, float *y) {
    (void)x, (void)y;
    return 0;
}
void port_wii_remote_turn(float *x, float *y) {
    *x = *y = 0;
}
#endif
