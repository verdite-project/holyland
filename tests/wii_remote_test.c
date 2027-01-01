/* port/sdk/wii_remote.c: each of the Wii Remote's buttons is the gamepad button it says, as SDL reads it back; its
   pointer turns the view in play and is gone in menus. The reader and the rest of the port are
   stood in for here. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "port/controls.h"
#include "port/overlay.h"
#include "port/own_text.h"
#include "port/platform.h"
#include "port/present_vk.h"
#include "port/wii_link.h"
#include "port/wii_remote.h"

static int failed;

static void check(const char *what, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

/* ---- What the remote and the port do now --------------------------------------------------------- */
static WiiState remote = {.connected = 1, .nunchuk = 1};
static WiiLinkSettings given;
static int attack = BINDING_NONE; /* its second controller slot */
static int in_menus, layer_open, rumbling;

void wii_link_start(void) {
}
void wii_link_find(void) {
}
WiiState wii_link_look(void) {
    return remote;
}
void wii_link_set(WiiLinkSettings settings) {
    given = settings;
}
void wii_link_rumble(int on) {
    rumbling = on;
}
int wii_link_pointer(WiiPlace *place) {
    *place = remote.pointer.place;
    return remote.pointer.shown;
}
static int speaker_on, heard, loudest;
int wii_link_speaker_on(void) {
    return speaker_on;
}
void wii_link_speak(const int16_t *samples, size_t count) {
    heard += (int)count;
    loudest = samples[count - 1];
}
PortDevice port_controls_device(void) {
    return PORT_DEVICE_WII_REMOTE;
}
int port_controls_binding(int action, int slot) {
    return action == ACTION_SQUARE && slot == BINDING_SLOTS - 1 ? attack : BINDING_NONE;
}
int port_controls_in_menus(void) {
    return in_menus;
}
int port_overlay_holds_input(void) {
    return layer_open;
}
void *port_video_window(void) {
    return NULL;
}
void port_video_fit(int out_w, int out_h, int *x, int *y, int *width, int *height) {
    *x = *y = 0;
    *width = out_w;
    *height = out_h;
}
const char *port_own_text(const char *english) {
    return english;
}

/* ---- Tests --------------------------------------------------------------------------------------- */
static void poll(WiiState state) {
    state.connected = state.nunchuk = 1;
    remote = state;
    port_wii_remote_poll();
    SDL_UpdateGamepads();
}

static void test_buttons(SDL_Gamepad *pad) {
    static const struct {
        const char *what;
        WiiState state;
        SDL_GamepadButton button;
    } lines[] = {
        {"A is south", {.buttons = WII_BUTTON_A}, SDL_GAMEPAD_BUTTON_SOUTH},
        {"B is east", {.buttons = WII_BUTTON_B}, SDL_GAMEPAD_BUTTON_EAST},
        {"1 is west", {.buttons = WII_BUTTON_ONE}, SDL_GAMEPAD_BUTTON_WEST},
        {"2 is north", {.buttons = WII_BUTTON_TWO}, SDL_GAMEPAD_BUTTON_NORTH},
        {"- is back", {.buttons = WII_BUTTON_MINUS}, SDL_GAMEPAD_BUTTON_BACK},
        {"+ is start", {.buttons = WII_BUTTON_PLUS}, SDL_GAMEPAD_BUTTON_START},
        {"Home is the guide button", {.buttons = WII_BUTTON_HOME}, SDL_GAMEPAD_BUTTON_GUIDE},
        {"up", {.buttons = WII_BUTTON_UP}, SDL_GAMEPAD_BUTTON_DPAD_UP},
        {"down", {.buttons = WII_BUTTON_DOWN}, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
        {"left", {.buttons = WII_BUTTON_LEFT}, SDL_GAMEPAD_BUTTON_DPAD_LEFT},
        {"right", {.buttons = WII_BUTTON_RIGHT}, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {"C is the left shoulder", {.c = 1}, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
        {"Z is the right shoulder", {.z = 1}, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
        {"a swing is misc2", {.swing = 1}, SDL_GAMEPAD_BUTTON_MISC2},
        {"the Nunchuk's is misc5", {.nunchuk_swing = 1}, SDL_GAMEPAD_BUTTON_MISC5},
    };

    for (size_t i = 0; i < SDL_arraysize(lines); i++) {
        int right = 1;

        poll(lines[i].state);
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++) {
            right = right && SDL_GetGamepadButton(pad, (SDL_GamepadButton)b) == (b == (int)lines[i].button);
        }
        check(lines[i].what, right);
    }
}

static void test_speaker(void) {
    static const int16_t samples[100] = {[63] = 20000, [99] = -20000};

    check("no speaker, nobody listens", !port_wii_speaker_listens());
    speaker_on = 1;
    check("one that is on is listened to", port_wii_speaker_listens());
    port_wii_set_speaker_volume(50);
    port_wii_speaker_play(samples, 100);
    check("every sample, at the volume set", heard == 100 && loudest < -10000 && loudest >= -16384);
    port_wii_set_speaker_volume(0);
    check("volume 0 is off", !port_wii_speaker_listens());
    port_wii_set_speaker_volume(300);
    check("100 at most", port_wii_speaker_volume() == 100);
}

static WiiState pointing(float x, float y, uint32_t buttons) {
    return (WiiState){.buttons = buttons, .pointer = {.shown = 1, .place = {x, y}}};
}

static void test_pointer(SDL_Gamepad *pad) {
    float x, y, mark_x, mark_y;

    poll((WiiState){.stick_x = 1, .stick_y = 1});
    check("the Nunchuk's stick is the left one, up as SDL has it",
          SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) > 32000 && SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) < -32000);
    poll(pointing(0.9f, 0, 0));
    check("pointing right turns right", SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) > 8000);
    check("a reticle in play", port_wii_remote_reticle(&mark_x, &mark_y) && mark_x > 0.94f);
    port_wii_remote_turn(&x, &y);
    check("and it says which way the view turns", x > 0.2f && y == 0);
    poll(pointing(0, 0, 0));
    port_wii_remote_turn(&x, &y);
    check("none in the calm zone", x == 0 && y == 0);
    for (int i = 0; i < 2; i++) {
        in_menus = i == 0;
        layer_open = i == 1;
        poll(pointing(0.9f, 0, WII_BUTTON_A));
        check(i == 0 ? "no pointer in the game's menus" : "nor in the menus over the game",
              !port_wii_remote_reticle(&mark_x, &mark_y) && SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) == 0);
        check("and A confirms", SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH));
    }
    in_menus = layer_open = 0;
}

static void test_pointer_waits(void) {
    attack = BINDING_PAD | SDL_GAMEPAD_BUTTON_MISC5;
    poll((WiiState){0});
    check("the Nunchuk's swing bound: the remote only points", !given.remote_swings);
    attack = BINDING_PAD | SDL_GAMEPAD_BUTTON_MISC2;
    poll((WiiState){0});
    check("the remote's bound: the pointer waits for it", given.remote_swings);
}

int main(void) {
    SDL_Gamepad *pad = NULL;
    SDL_JoystickID *pads;
    int count = 0;

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        printf("FAIL SDL: %s\n", SDL_GetError());
        return 1;
    }
    port_wii_remote_poll();
    SDL_PumpEvents();
    pads = SDL_GetGamepads(&count);
    for (int i = 0; pads != NULL && i < count && pad == NULL; i++) {
        pad = port_wii_remote_is(pads[i]) ? SDL_OpenGamepad(pads[i]) : NULL;
    }
    SDL_free(pads);
    check("it is a gamepad", pad != NULL);
    if (pad != NULL) {
        test_speaker();
    test_buttons(pad);
        test_pointer(pad);
        test_pointer_waits();
        SDL_RumbleGamepad(pad, 0xFFFF, 0, 1000);
        check("rumble reaches the remote", rumbling);
        SDL_CloseGamepad(pad);
    }
    remote = (WiiState){0};
    port_wii_remote_poll();
    check("gone with the remote", !port_wii_remote_connected());
    SDL_Quit();
    return failed != 0;
}
