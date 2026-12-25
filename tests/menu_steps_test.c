/* A menu's steps (game/menu_steps.c): one as a direction is pressed however quick the taps, repeats at the game's
   times while it is held, and a stick that wavers at the edge of a push stepping once. */
#include <stdio.h>

#include "port/menu_steps.h"

static int failures;

#define CHECK(condition)                                                                                       \
    do {                                                                                                       \
        if (!(condition)) {                                                                                    \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                    \
            failures++;                                                                                        \
        }                                                                                                      \
    } while (0)

static void test_step_on_press(void) {
    MenuSteps steps = {0, 0};

    CHECK(port_menu_steps_frame(&steps, 0) == 0);
    CHECK(port_menu_steps_frame(&steps, 1) == 1);
    CHECK(port_menu_steps_frame(&steps, 1) == 0);
    CHECK(port_menu_steps_frame(&steps, 0) == 0); /* nothing more as it is let go */
}

static void test_no_tap_dropped(void) {
    MenuSteps steps = {0, 0};
    int taps;
    int sum = 0;

    for (taps = 0; taps < 10; taps++) { /* the quickest there is: a frame down, a frame up */
        sum += port_menu_steps_frame(&steps, -1);
        sum += port_menu_steps_frame(&steps, 0);
    }
    CHECK(sum == -10);
}

static void test_repeats_while_held(void) {
    MenuSteps steps = {0, 0};
    int frame;

    for (frame = 0; frame <= 60; frame++) {
        int expected = frame == 0 || (frame >= 20 && frame % 10 == 0);

        CHECK(port_menu_steps_frame(&steps, 1) == expected);
    }
}

static void test_turning_round_steps_at_once(void) {
    MenuSteps steps = {0, 0};
    int frame;

    for (frame = 0; frame < 19; frame++) {
        port_menu_steps_frame(&steps, 1);
    }
    CHECK(port_menu_steps_frame(&steps, -1) == -1);
    for (frame = 1; frame < 20; frame++) {
        CHECK(port_menu_steps_frame(&steps, -1) == 0); /* the wait starts again */
    }
    CHECK(port_menu_steps_frame(&steps, -1) == -1);
}

static void test_stick(void) {
    CHECK(port_menu_stick_direction(0, 128) == 0);
    CHECK(port_menu_stick_direction(0, 0x40) == 0); /* the game's edges */
    CHECK(port_menu_stick_direction(0, 0x3F) == -1);
    CHECK(port_menu_stick_direction(0, 0xC0) == 0);
    CHECK(port_menu_stick_direction(0, 0xC1) == 1);
    CHECK(port_menu_stick_direction(-1, 0x44) == -1); /* wavering at the edge */
    CHECK(port_menu_stick_direction(1, 0xBC) == 1);
    CHECK(port_menu_stick_direction(-1, 128) == 0);
    CHECK(port_menu_stick_direction(1, 128) == 0);
    CHECK(port_menu_stick_direction(1, 0) == -1); /* flicked across */
    CHECK(port_menu_stick_direction(-1, 255) == 1);
}

int main(void) {
    test_step_on_press();
    test_no_tap_dropped();
    test_repeats_while_held();
    test_turning_round_steps_at_once();
    test_stick();
    if (failures == 0) {
        printf("menu steps: all pass\n");
    }
    return failures != 0;
}
