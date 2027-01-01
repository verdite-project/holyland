/* port/sdk/menu_buttons.c, port/sdk/controller_presets.c and port/sdk/gamecube_pad.c: with no menu row bound every button does what it did, a
   row's button does only that in menus, and the presets give no button two jobs.

     menu_buttons_test */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "port/controller_presets.h"
#include "port/controls.h"
#include "port/gamecube_pad.h"
#include "port/menu_buttons.h"

static int failed, checked;

static void check(const char *what, int ok) {
    checked++;
    if (!ok) {
        failed++;
    }
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

#define PAD(name) (BINDING_PAD | SDL_GAMEPAD_BUTTON_##name)
#define TRIGGER(name) (BINDING_TRIGGER | SDL_GAMEPAD_AXIS_##name##_TRIGGER)
#define KEY(name) (BINDING_KEY | SDL_SCANCODE_##name)

typedef struct {
    int of[ACTION_COUNT][BINDING_SLOTS];
} Table;

/* The PS2's buttons on a controller and a few keys, as the port's defaults have them */
static Table defaults(void) {
    Table t = {{[ACTION_UP] = {KEY(UP), 0, PAD(DPAD_UP)},
                [ACTION_CROSS] = {KEY(F), 0, PAD(SOUTH)},
                [ACTION_CIRCLE] = {KEY(ESCAPE), KEY(TAB), PAD(EAST)},
                [ACTION_SQUARE] = {KEY(SPACE), 0, PAD(WEST)},
                [ACTION_TRIANGLE] = {KEY(Q), 0, PAD(NORTH)},
                [ACTION_L1] = {KEY(Z), 0, PAD(LEFT_SHOULDER)},
                [ACTION_R1] = {KEY(C), 0, PAD(RIGHT_SHOULDER)},
                [ACTION_L2] = {0, 0, TRIGGER(LEFT)},
                [ACTION_R2] = {0, 0, TRIGGER(RIGHT)},
                [ACTION_START] = {KEY(RETURN), 0, PAD(START)},
                [ACTION_SELECT] = {0, 0, PAD(BACK)},
                [ACTION_RUN] = {KEY(LSHIFT)},
                [ACTION_MAP] = {KEY(M)},
                [ACTION_WEAPON_SWAP] = {KEY(1), KEY(R), PAD(DPAD_RIGHT)},
                [ACTION_SPELL_SWAP] = {KEY(2), KEY(T), PAD(DPAD_LEFT)},
                [ACTION_HOTKEY_NEXT] = {KEY(3), KEY(G), PAD(DPAD_DOWN)},
                [ACTION_HOTKEY_PREVIOUS] = {KEY(4), 0, PAD(DPAD_UP)}}};

    return t;
}

static Table with_preset(ControllerPreset preset) {
    const Table usual = defaults();
    Table t = usual;

    for (int action = 0; action < ACTION_COUNT; action++) {
        ControllerSlots slots = controller_preset_slots(preset, action, usual.of[action]);

        memcpy(&t.of[action][BINDING_PAD_SLOT], slots.slot, sizeof(slots.slot));
    }
    return t;
}

/* The one action `binding` presses: -1 none, -2 more than one */
static int presses(const Table *t, ButtonsUse use, int binding) {
    int found = -1;

    for (int action = 0; action < ACTION_COUNT; action++) {
        for (int slot = 0; slot < BINDING_SLOTS; slot++) {
            int pressed = t->of[action][slot] == binding ? menu_buttons_pressed(t->of, use, action, slot) : -1;

            if (pressed >= 0) {
                found = found == -1 || found == pressed ? pressed : -2;
            }
        }
    }
    return found;
}

static void test_defaults(void) {
    Table t = defaults();
    int same = 1;

    for (int action = 0; action < ACTION_COUNT; action++) {
        for (int slot = 0; slot < BINDING_SLOTS; slot++) {
            int wanted = t.of[action][slot] != BINDING_NONE ? action : -1;

            same = same && menu_buttons_pressed(t.of, BUTTONS_IN_PLAY, action, slot) == wanted &&
                   menu_buttons_pressed(t.of, BUTTONS_IN_MENUS, action, slot) == wanted;
        }
    }
    check("no row bound: every binding presses its own action, in play and in menus", same);
    check("the PC's menus: south confirms", menu_buttons_row(t.of, PAD(SOUTH)) == ACTION_MENU_CONFIRM);
    check("east goes back", menu_buttons_row(t.of, PAD(EAST)) == ACTION_MENU_BACK);
    check("west is Square's", menu_buttons_row(t.of, PAD(WEST)) == ACTION_MENU_SQUARE);
    check("the shoulders change the page", menu_buttons_row(t.of, PAD(LEFT_SHOULDER)) == ACTION_MENU_PREVIOUS_PAGE &&
                                               menu_buttons_row(t.of, PAD(RIGHT_SHOULDER)) == ACTION_MENU_NEXT_PAGE);
    check("the triggers, a key and no binding are no row's", menu_buttons_row(t.of, TRIGGER(LEFT)) == -1 &&
                                                                 menu_buttons_row(t.of, KEY(F)) == -1 &&
                                                                 menu_buttons_row(t.of, BINDING_NONE) == -1);
    check("the pictures are the usual ones", menu_buttons_picture(t.of, ACTION_MENU_BACK) == PAD(EAST));
    check("a hint shows play's button", menu_buttons_shown(t.of, ACTION_CROSS, BINDING_PAD_SLOT) == ACTION_CROSS);
}

static void test_one_row(void) {
    Table t = defaults();

    t.of[ACTION_MENU_BACK][3] = PAD(WEST); /* (the second controller slot alone) */
    check("a row's button presses its PS2 button in menus", presses(&t, BUTTONS_IN_MENUS, PAD(WEST)) == ACTION_CIRCLE);
    check("and what it is bound to in play", presses(&t, BUTTONS_IN_PLAY, PAD(WEST)) == ACTION_SQUARE);
    check("the button it stands in for rests in menus", presses(&t, BUTTONS_IN_MENUS, PAD(EAST)) == -1);
    check("but not in play", presses(&t, BUTTONS_IN_PLAY, PAD(EAST)) == ACTION_CIRCLE);
    check("the keys are as they were", presses(&t, BUTTONS_IN_MENUS, KEY(ESCAPE)) == ACTION_CIRCLE);
    check("the PC's menus follow it", menu_buttons_row(t.of, PAD(WEST)) == ACTION_MENU_BACK);
    check("east no longer goes back there", menu_buttons_row(t.of, PAD(EAST)) == -1);
    check("the hint shows the row's", menu_buttons_shown(t.of, ACTION_CIRCLE, BINDING_PAD_SLOT) == ACTION_MENU_BACK);
    check("the keyboard's hint does not", menu_buttons_shown(t.of, ACTION_CIRCLE, 0) == ACTION_CIRCLE);
    check("the picture is the row's", menu_buttons_picture(t.of, ACTION_MENU_BACK) == PAD(WEST));

    t = defaults();
    t.of[ACTION_MENU_CONFIRM][0] = KEY(E);
    check("a row's key confirms", presses(&t, BUTTONS_IN_MENUS, KEY(E)) == ACTION_CROSS);
    check("in play's place on the keyboard", presses(&t, BUTTONS_IN_MENUS, KEY(F)) == -1);
    check("the controller's still confirms", presses(&t, BUTTONS_IN_MENUS, PAD(SOUTH)) == ACTION_CROSS &&
                                                 menu_buttons_row(t.of, PAD(SOUTH)) == ACTION_MENU_CONFIRM);
}

static void test_default_preset(void) {
    Table usual = defaults(), t = with_preset(CONTROLLER_PRESET_DEFAULT);

    check("the default preset is the default table", memcmp(&usual, &t, sizeof(t)) == 0);
}

static void test_gamecube(void) {
    static const struct {
        const char *what;
        int binding, in_play, in_menus;
    } lines[] = {
        {"A uses and confirms", PAD(SOUTH), ACTION_CROSS, ACTION_CROSS},
        {"B attacks and goes back", PAD(WEST), ACTION_SQUARE, ACTION_CIRCLE},
        {"X opens the menu and closes it", PAD(EAST), ACTION_CIRCLE, ACTION_CIRCLE},
        {"Y uses the shortcut and is Square in menus", PAD(NORTH), ACTION_SELECT, ACTION_SQUARE},
        {"Z opens the map and is Triangle in menus", PAD(RIGHT_SHOULDER), ACTION_MAP, ACTION_TRIANGLE},
        {"L runs and turns the page back", TRIGGER(LEFT), ACTION_RUN, ACTION_L1},
        {"L's click keeps running", PAD(MISC3), ACTION_TOGGLE_RUN, ACTION_TOGGLE_RUN},
        {"R casts and turns the page", TRIGGER(RIGHT), ACTION_TRIANGLE, ACTION_R1},
        {"R's click does nothing more than the pull", PAD(MISC4), -1, -1},
        {"Start pauses", PAD(START), ACTION_START, ACTION_START},
    };
    Table usual = defaults(), t = with_preset(CONTROLLER_PRESET_GAMECUBE);
    int keys_kept = 1, hands_kept = 1;

    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
        check(lines[i].what, presses(&t, BUTTONS_IN_PLAY, lines[i].binding) == lines[i].in_play &&
                                 presses(&t, BUTTONS_IN_MENUS, lines[i].binding) == lines[i].in_menus);
    }
    for (int action = ACTION_WEAPON_SWAP; action <= ACTION_HOTKEY_PREVIOUS; action++) {
        hands_kept = hands_kept && memcmp(usual.of[action], t.of[action], sizeof(t.of[action])) == 0;
    }
    check("the d-pad stays the hands'", hands_kept && t.of[ACTION_HOTKEY_PREVIOUS][BINDING_PAD_SLOT] == PAD(DPAD_UP));
    for (int action = 0; action < ACTION_COUNT; action++) {
        keys_kept = keys_kept && memcmp(usual.of[action], t.of[action], sizeof(int) * BINDING_PAD_SLOT) == 0;
    }
    check("the keys and mouse are left alone", keys_kept);
    check("in the PC's menus A, B, X, L and R do as in the game's",
          menu_buttons_row(t.of, PAD(SOUTH)) == ACTION_MENU_CONFIRM &&
              menu_buttons_row(t.of, PAD(WEST)) == ACTION_MENU_BACK &&
              menu_buttons_row(t.of, TRIGGER(LEFT)) == ACTION_MENU_PREVIOUS_PAGE &&
              menu_buttons_row(t.of, TRIGGER(RIGHT)) == ACTION_MENU_NEXT_PAGE &&
              menu_buttons_row(t.of, PAD(EAST)) == ACTION_MENU_BACK);
    check("Z does nothing in the PC's menus' own: Start + Z closes them",
          menu_buttons_row(t.of, PAD(RIGHT_SHOULDER)) == ACTION_MENU_TRIANGLE);
}

static void test_wii_remote(void) {
    static const struct {
        const char *what;
        int binding, in_play, in_menus;
    } lines[] = {
        {"A uses and confirms", PAD(SOUTH), ACTION_CROSS, ACTION_CROSS},
        {"B casts and goes back", PAD(EAST), ACTION_TRIANGLE, ACTION_CIRCLE},
        {"the Nunchuk's swing attacks and does nothing in menus", PAD(MISC5), ACTION_SQUARE, -1},
        {"the remote's does nothing", PAD(MISC2), -1, -1},
        {"C attacks and turns the page back", PAD(LEFT_SHOULDER), ACTION_SQUARE, ACTION_L1},
        {"Z runs and turns the page", PAD(RIGHT_SHOULDER), ACTION_RUN, ACTION_R1},
        {"+ opens the menu and closes it", PAD(START), ACTION_CIRCLE, ACTION_CIRCLE},
        {"- uses the shortcut", PAD(BACK), ACTION_SELECT, ACTION_SELECT},
        {"1 opens the map and is Square in menus", PAD(WEST), ACTION_MAP, ACTION_SQUARE},
        {"2 shows the minimap and is Triangle in menus", PAD(NORTH), ACTION_MINIMAP, ACTION_TRIANGLE},
    };
    Table usual = defaults(), t = with_preset(CONTROLLER_PRESET_WII_REMOTE);
    int kept = 1;

    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
        const int play = presses(&t, BUTTONS_IN_PLAY, lines[i].binding), menus = presses(&t, BUTTONS_IN_MENUS, lines[i].binding);

        check(lines[i].what, play == lines[i].in_play && menus == lines[i].in_menus);
    }
    for (int action = 0; action < ACTION_COUNT; action++) {
        kept = kept && memcmp(usual.of[action], t.of[action], sizeof(int) * BINDING_PAD_SLOT) == 0;
    }
    check("the Wii Remote's leaves the keys and mouse alone", kept);
    check("and the d-pad the hands'", t.of[ACTION_HOTKEY_PREVIOUS][BINDING_PAD_SLOT] == PAD(DPAD_UP));
}

#define BIT(name) (1u << SDL_GAMEPAD_BUTTON_##name)

static void test_opening(void) {
    const uint32_t full = UINT32_MAX;
    const uint32_t gamecube = BIT(SOUTH) | BIT(EAST) | BIT(WEST) | BIT(NORTH) | BIT(START) | BIT(RIGHT_SHOULDER);
    ButtonPair pair;

    check("Start then Select opens the menu", menu_buttons_open_menu(full, BIT(START), SDL_GAMEPAD_BUTTON_BACK));
    check("Select then Start too", menu_buttons_open_menu(full, BIT(BACK), SDL_GAMEPAD_BUTTON_START));
    check("and with both already down", menu_buttons_open_menu(full, BIT(BACK) | BIT(START), SDL_GAMEPAD_BUTTON_START));
    check("L3 and R3, either first", menu_buttons_open_menu(full, BIT(LEFT_STICK), SDL_GAMEPAD_BUTTON_RIGHT_STICK) &&
                                         menu_buttons_open_menu(full, BIT(RIGHT_STICK), SDL_GAMEPAD_BUTTON_LEFT_STICK));
    check("Start alone does not", !menu_buttons_open_menu(full, 0, SDL_GAMEPAD_BUTTON_START));
    check("Start + R1 does not where there is a Select",
          !menu_buttons_open_menu(full, BIT(RIGHT_SHOULDER), SDL_GAMEPAD_BUTTON_START));
    check("another button with the pair held does not",
          !menu_buttons_open_menu(full, BIT(BACK) | BIT(START), SDL_GAMEPAD_BUTTON_SOUTH));
    check("a GameCube's Start and Z, either first",
          menu_buttons_open_menu(gamecube, BIT(START), SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) &&
              menu_buttons_open_menu(gamecube, BIT(RIGHT_SHOULDER), SDL_GAMEPAD_BUTTON_START));
    check("its Start and Select, when it has one",
          menu_buttons_open_menu(gamecube | BIT(BACK), BIT(START), SDL_GAMEPAD_BUTTON_BACK));
    pair = menu_buttons_open_pair(gamecube);
    check("and they are what it is shown",
          pair.first == SDL_GAMEPAD_BUTTON_START && pair.second == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    pair = menu_buttons_open_pair(full);
    check("L3 + R3 are shown where there are both",
          pair.first == SDL_GAMEPAD_BUTTON_LEFT_STICK && pair.second == SDL_GAMEPAD_BUTTON_RIGHT_STICK);
}

static void test_mapping(void) {
    static const char xbox[] = "0300,8BitDo,type:xbox360,a:b0,b:b1,x:b2,back:b6,leftstick:b9,rightstick:b10,leftx:a0,crc:1,";
    static const char wanted[] =
        "0300,8BitDo,a:b0,x:b1,b:b2,back:b6,misc3:b9,misc4:b10,leftx:a0,crc:1,type:gamecube,";
    char out[256], small[sizeof(wanted) - 1], fits[sizeof(wanted)];

    check("an Xbox mapping becomes a GameCube's", gamecube_pad_mapping(xbox, out, sizeof(out)) && strcmp(out, wanted) == 0);
    check("once only", !gamecube_pad_mapping(wanted, out, sizeof(out)));
    check("it fits its own length", gamecube_pad_mapping(xbox, fits, sizeof(fits)) && strcmp(fits, wanted) == 0);
    check("and not one less", !gamecube_pad_mapping(xbox, small, sizeof(small)));
    check("no last comma is no trouble", gamecube_pad_mapping("0300,Pad,b:b1", out, sizeof(out)) &&
                                             strcmp(out, "0300,Pad,x:b1,type:gamecube,") == 0);
    check("what is no mapping is refused", !gamecube_pad_mapping(NULL, out, sizeof(out)) &&
                                               !gamecube_pad_mapping("", out, sizeof(out)) &&
                                               !gamecube_pad_mapping("0300", out, sizeof(out)));
}

static void test_start(void) {
    StartPress start = {0};

    check("Start does nothing while down", !menu_buttons_start(&start, 1, 1000) && !menu_buttons_start(&start, 1, 3000));
    check("it presses when let go", menu_buttons_start(&start, 0, 3010) && menu_buttons_start(&start, 0, 3100));
    check("for a moment", !menu_buttons_start(&start, 0, 3110) && !menu_buttons_start(&start, 0, 3010 + 5));
    menu_buttons_start(&start, 1, 4000);
    start = (StartPress){0}; /* (the player menu opened) */
    check("not at all when a menu opened meanwhile", !menu_buttons_start(&start, 0, 4100));
    menu_buttons_start(&start, 1, UINT32_MAX - 10);
    check("the clock may start again", menu_buttons_start(&start, 0, UINT32_MAX - 5) &&
                                           menu_buttons_start(&start, 0, 20) && !menu_buttons_start(&start, 0, 200));
}

int main(void) {
    test_start();
    test_mapping();
    test_opening();
    test_defaults();
    test_one_row();
    test_default_preset();
    test_gamecube();
    test_wii_remote();
    printf("%d checked, %d failed\n", checked, failed);
    return failed != 0;
}
