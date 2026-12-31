/* port/sdk/wheel_presses.c: the mouse wheel's notches as presses.

     wheel_presses_test */
#include <limits.h>
#include <stdio.h>

#include "port/wheel_presses.h"

#define UP (1u << WHEEL_UP)
#define DOWN (1u << WHEEL_DOWN)

static int failed;

static void check_is(const char *what, int got, int wanted) {
    if (got != wanted) {
        failed++;
        printf("FAIL %s: %d, not %d\n", what, got, wanted);
    } else {
        printf("ok   %s\n", what);
    }
}

typedef struct {
    int presses, reads_down, shortest_down, shortest_rest;
} Seen;

/* `reads` reads: the presses of `button`, and the shortest press and rest between two */
static Seen watch(WheelPresses *wheel, unsigned int button, int reads) {
    Seen seen = {0, 0, INT_MAX, INT_MAX};
    int run = 0, was_down = 0;

    for (int i = 0; i < reads; i++) {
        int down = (wheel_presses_read(wheel) & button) != 0;

        if (down != was_down) {
            if (was_down && run < seen.shortest_down) {
                seen.shortest_down = run;
            }
            if (!was_down && seen.presses > 0 && run < seen.shortest_rest) {
                seen.shortest_rest = run;
            }
            seen.presses += down;
            run = 0;
        }
        run++;
        seen.reads_down += down;
        was_down = down;
    }
    return seen;
}

static void test_rest(void) {
    WheelPresses wheel = {0};

    check_is("at rest nothing is pressed", watch(&wheel, UP | DOWN, 30).presses, 0);
}

static void test_one_notch(void) {
    WheelPresses wheel = {0};
    Seen seen;

    wheel_presses_turn(&wheel, 1);
    seen = watch(&wheel, UP, 60);
    check_is("a notch up is one press", seen.presses, 1);
    check_is("held as a tap is", seen.reads_down, WHEEL_HOLD_READS);
    wheel_presses_turn(&wheel, -1);
    check_is("a notch down is down at the next read", (int)wheel_presses_read(&wheel), (int)DOWN);
}

static void test_fast(void) {
    WheelPresses wheel = {0};
    Seen seen;

    wheel_presses_turn(&wheel, 1);
    wheel_presses_turn(&wheel, 1);
    wheel_presses_turn(&wheel, 1);
    seen = watch(&wheel, UP, 60);
    check_is("three quick notches are three presses", seen.presses, 3);
    check_is("each down long enough to be seen", seen.shortest_down, WHEEL_SHORT_READS);
    check_is("and let go between", seen.shortest_rest, WHEEL_REST_READS);
}

static void test_flick(void) {
    WheelPresses wheel = {0};

    wheel_presses_turn(&wheel, INT_MAX);
    wheel_presses_turn(&wheel, INT_MAX);
    check_is("a flick's notches past the most are dropped", watch(&wheel, UP, 200).presses, WHEEL_WAITING_MOST);
    wheel_presses_turn(&wheel, INT_MIN);
    check_is("the same down", watch(&wheel, DOWN, 200).presses, WHEEL_WAITING_MOST);
}

static void test_turned_back(void) {
    WheelPresses wheel = {0};
    unsigned int down = 0;

    wheel_presses_turn(&wheel, 4);
    wheel_presses_read(&wheel);
    wheel_presses_turn(&wheel, -1);
    for (int i = 0; i < WHEEL_SHORT_READS; i++) {
        down = wheel_presses_read(&wheel);
    }
    check_is("turned back, the other way is pressed at once", (int)down, (int)DOWN);
    check_is("and what waited is dropped", watch(&wheel, UP, 60).presses, 0);
}

int main(void) {
    test_rest();
    test_one_notch();
    test_fast();
    test_flick();
    test_turned_back();
    printf("%d failed\n", failed);
    return failed != 0;
}
