/* reach_rules_test.c: what is in front of the player for Easier Interaction (game/reach_rules.h) */
#include <math.h>
#include <stdio.h>

#include "reach_rules.h"

static int failures;

static void is(const char *what, int got, int want) {
    if (got != want) {
        printf("%s: %d, not %d\n", what, got, want);
        failures++;
    }
}

int main(void) {
    static const float level[3] = {0, 0, 1}, up[3] = {0, -0.5f, 0.8660254f}, down[3] = {0, 0.8480481f, 0.5299192f};
    static const float floor_ahead[3] = {0, 190, 200}, floor_aside[3] = {190, 190, 200}, floor_wide[3] = {210, 190, 200};
    static const float floor_behind[3] = {0, 190, -200}, feet[3] = {0, 190, -50}, past_feet[3] = {0, 190, -70};
    static const float pedestal[3] = {100, 50, 200}, overhead[3] = {0, -400, 200}, here[3] = {0, 0, 0};
    /* 400 asks for item 14; 500 sets a variable with the same words as asking for 9, then asks for 7 and compares
       another variable with 300 */
    static const uint32_t script[] = {
        0x1900000 | 400, 0x1920000 | 0x100, 9, 0x40001, 0x20, 0, 0x40000, 14, 0x1F40000, 0x1910000,
        0x1900000 | 500, 0x1960000 | 6, 9, 0x40001, 0x20, 0, 0x40000, 9,
        0x1920000 | 0x200, 9, 0x40001, 0x20, 0, 0x40000, 7, 0x10A01, 0x148, 0, 0x40000, 300, 0x1910000,
        0x1900000 | 0x7FFE,
    };

    is("level view, on the floor", reach_item_in_front(floor_ahead, level), 1);
    is("looking down", reach_item_in_front(floor_ahead, down), 1);
    is("looking up", reach_item_in_front(floor_ahead, up), 0);
    is("to the side", reach_item_in_front(floor_aside, level), 1);
    is("too far to the side", reach_item_in_front(floor_wide, level), 0);
    is("behind", reach_item_in_front(floor_behind, level), 0);
    is("at the feet", reach_item_in_front(feet, level), 1);
    is("behind the feet", reach_item_in_front(past_feet, level), 0);

    is("pedestal", reach_thing_in_front(pedestal, level), 1);
    is("pedestal behind", reach_thing_in_front(floor_behind, level), 0);
    is("overhead", reach_thing_in_front(overhead, level), 0);
    is("centred", reach_centredness(level, level) > reach_centredness(pedestal, level), 1);
    is("no way at all", reach_centredness(here, level) == 1.0f, 1);

    is("asked for", reach_script_asks_for(script, 400, 14), 1);
    is("another item", reach_script_asks_for(script, 400, 7), 0);
    is("the next script's", reach_script_asks_for(script, 500, 7), 1);
    is("only set", reach_script_asks_for(script, 500, 9), 0);
    is("another variable", reach_script_asks_for(script, 500, 300), 0);
    is("no such script", reach_script_asks_for(script, 450, 14), 0);
    is("no script", reach_script_asks_for(NULL, 400, 14), 0);
    if (failures == 0) {
        printf("reach_rules: ok\n");
    }
    return failures != 0;
}
