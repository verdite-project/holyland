/* port/sdk/run_pull.c: how far a trigger is pulled as a share of the run, and that share as a speed.

     run_pull_test */
#include <stdio.h>

#include "port/run_pull.h"

static int failed, checked;

static void check(const char *what, int ok) {
    checked++;
    failed += !ok;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

int main(void) {
    int rises = 1, last = 0;

    check("at rest there is no run", run_pull_percent(0) == 0 && run_pull_percent(-32768) == 0);
    check("nor with a finger resting on it", run_pull_percent(32767 / 20) == 0);
    check("a light pull runs a little", run_pull_percent(32767 / 5) > 0 && run_pull_percent(32767 / 5) < 30);
    check("half way is about half", run_pull_percent(32767 / 2) > 40 && run_pull_percent(32767 / 2) < 65);
    check("a trigger that stops short of its end still runs whole", run_pull_percent(32767 * 9 / 10) == RUN_PULL_FULL);
    check("and so does the end", run_pull_percent(32767) == RUN_PULL_FULL);
    for (int axis = 0; axis <= 32767; axis++) {
        const int percent = run_pull_percent(axis);

        rises = rises && percent >= last && percent - last <= 1;
        last = percent;
    }
    check("it rises without a step", rises);
    check("the whole run is the game's own speed exactly", run_pull_speed(RUN_PULL_FULL, 1.6f) == 1.6f);
    check("none is walking", run_pull_speed(0, 1.6f) == 1.0f);
    check("half is between", run_pull_speed(50, 1.6f) > 1.29f && run_pull_speed(50, 1.6f) < 1.31f);
    check("the whole run drains the gauges as the game does", run_pull_drain(RUN_PULL_FULL, 83) == 83);
    check("half of it about half", run_pull_drain(50, 83) == 42);
    check("the lightest run still drains", run_pull_drain(1, 83) == 1);
    check("walking does not", run_pull_drain(0, 83) == 0);
    printf("%d checked, %d failed\n", checked, failed);
    return failed != 0;
}
