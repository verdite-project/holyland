/* port/sdk/wii_remote.c: each of the Wii Remote's buttons is the gamepad button it says, as SDL reads it back; its
   pointer turns the view in play, clicks in menus and is put away by the d-pad. The reader and the rest of the port are
   stood in for here. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "port/controls.h"
#include "port/menu_pointer.h"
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
static int in_menus, on_line, rumbling;

void wii_link_start(void) {
}
void wii_link_find(void) {
}
WiiState wii_link_look(void) {
    return remote;
}
void wii_link_set(WiiLinkSettings settings) {
    (void)settings;
}
void wii_link_rumble(int on) {
    rumbling = on;
}
int wii_link_pointer(WiiPlace *place) {
    *place = remote.pointer.place;
    return remote.pointer.shown;
}
PortDevice port_controls_device(void) {
    return PORT_DEVICE_WII_REMOTE;
}
int port_controls_in_menus(void) {
    return in_menus;
}
int port_overlay_holds_input(void) {
    return 0;
}
int port_overlay_event(const void *event) {
    (void)event;
    return 0;
}
int port_menu_pointer_active(void) {
    return in_menus;
}
int port_menu_pointer_on_line(void) {
    return on_line;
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

static WiiState pointing(float x, float y, uint32_t buttons) {
    return (WiiState){.buttons = buttons, .pointer = {.shown = 1, .place = {x, y}}};
}

static void test_pointer(SDL_Gamepad *pad) {
    double x, y;
    int clicking;
    float mark_x, mark_y;

    poll((WiiState){.stick_x = 1, .stick_y = 1});
    check("the Nunchuk's stick is the left one, up as SDL has it",
          SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) > 32000 && SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) < -32000);
    poll(pointing(0.9f, 0, 0));
    check("pointing right turns right", SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) > 8000);
    check("a reticle in play", port_wii_remote_mark(&mark_x, &mark_y) == POINTER_MARK_RETICLE && mark_x > 0.94f);
    in_menus = 1;
    poll(pointing(0.9f, 0, 0));
    check("the view rests in menus", SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) == 0);
    check("an arrow there", port_wii_remote_mark(&mark_x, &mark_y) == POINTER_MARK_ARROW &&
                                port_wii_remote_arrow(&x, &y, &clicking) && !clicking);
    poll(pointing(0.9f, 0, WII_BUTTON_A));
    check("A confirms with nothing under the arrow",
          SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH) && port_wii_remote_arrow(&x, &y, &clicking) && !clicking);
    poll(pointing(0.9f, 0, 0));
    on_line = 1;
    poll(pointing(0.9f, 0, WII_BUTTON_A));
    check("and clicks a line, without confirming too",
          !SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH) && port_wii_remote_arrow(&x, &y, &clicking) && clicking);
    poll(pointing(0.9f, 0, WII_BUTTON_DOWN));
    check("the d-pad puts the arrow away", !port_wii_remote_arrow(&x, &y, &clicking));
    poll(pointing(0.87f, 0, 0));
    check("a shaking hand does not bring it back", !port_wii_remote_arrow(&x, &y, &clicking));
    poll(pointing(0.5f, 0, 0));
    check("a moving one does", port_wii_remote_arrow(&x, &y, &clicking));
    in_menus = 0;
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
        test_buttons(pad);
        test_pointer(pad);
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
