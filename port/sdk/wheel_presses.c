/* The mouse wheel's notches as presses (port/include/port/wheel_presses.h) */
#include "port/wheel_presses.h"

static int clamped(int notches) {
    return notches > WHEEL_WAITING_MOST    ? WHEEL_WAITING_MOST
           : notches < -WHEEL_WAITING_MOST ? -WHEEL_WAITING_MOST
                                           : notches;
}

void wheel_presses_turn(WheelPresses *wheel, int notches) {
    if (notches == 0) {
        return;
    }
    if ((notches > 0) != (wheel->waiting > 0)) {
        wheel->waiting = 0;
    }
    wheel->waiting = clamped(wheel->waiting + clamped(notches));
}

/* The press now is over: held its time, or cut short by a notch that waits */
static int press_over(const WheelPresses *wheel) {
    return wheel->held_reads >= (wheel->waiting != 0 ? WHEEL_SHORT_READS : WHEEL_HOLD_READS);
}

static void start_waiting(WheelPresses *wheel) {
    WheelDirection next = wheel->waiting > 0 ? WHEEL_UP : WHEEL_DOWN;

    if (wheel->waiting == 0 || (next == wheel->direction && wheel->rest_reads > 0)) {
        return;
    }
    wheel->waiting += next == WHEEL_UP ? -1 : 1;
    wheel->direction = next;
    wheel->rest_reads = 0;
    wheel->held_reads = 1;
}

unsigned int wheel_presses_read(WheelPresses *wheel) {
    if (wheel->held_reads > 0 && !press_over(wheel)) {
        wheel->held_reads++;
        return 1u << wheel->direction;
    }
    if (wheel->held_reads > 0) {
        wheel->held_reads = 0;
        wheel->rest_reads = WHEEL_REST_READS;
    }
    start_waiting(wheel);
    if (wheel->held_reads > 0) {
        return 1u << wheel->direction;
    }
    if (wheel->rest_reads > 0) {
        wheel->rest_reads--;
    }
    return 0;
}
