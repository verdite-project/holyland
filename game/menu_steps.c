/* menu_steps.c: PC-only. A held direction as steps of a menu's cursor (port/include/port/menu_steps.h). Nothing here
   reads the game or the port, so tests/menu_steps_test.c runs it alone. */
#include "port/menu_steps.h"

/* the game's times: held on, its second step came 20 frames after the press, and the next ones every 10 */
#define FIRST_REPEAT_FRAMES 20
#define REPEAT_FRAMES 10

/* a stick's axis: the game's edges, and how far back it comes before the direction is let go */
#define STICK_LOW 0x40
#define STICK_HIGH 0xC0
#define STICK_RETURN 0x18

int port_menu_steps_frame(MenuSteps *steps, int direction) {
    if (direction != steps->direction) {
        steps->direction = direction;
        steps->held_frames = 0;
        return direction;
    }
    if (direction == 0) {
        return 0;
    }
    steps->held_frames++;
    if (steps->held_frames < FIRST_REPEAT_FRAMES) {
        return 0;
    }
    steps->held_frames -= REPEAT_FRAMES;
    return direction;
}

int port_menu_stick_direction(int previous, int axis) {
    int low = previous < 0 ? STICK_LOW + STICK_RETURN : STICK_LOW;
    int high = previous > 0 ? STICK_HIGH - STICK_RETURN : STICK_HIGH;

    if (axis < low) {
        return -1;
    }
    return axis > high ? 1 : 0;
}
