/* Running by how far a trigger is pulled: port/include/port/run_pull.h */
#include "port/run_pull.h"

#define AXIS_MAX 32767
/* The run starts past a resting finger, and is whole before the end: not every trigger reaches it */
#define START_PERCENT 10
#define WHOLE_PERCENT 85

int run_pull_percent(int axis) {
    const int start = AXIS_MAX * START_PERCENT / 100;
    const int whole = AXIS_MAX * WHOLE_PERCENT / 100;

    if (axis <= start) {
        return 0;
    }
    if (axis >= whole) {
        return RUN_PULL_FULL;
    }
    return 1 + (axis - start) * (RUN_PULL_FULL - 1) / (whole - start);
}

float run_pull_speed(int percent, float full) {
    if (percent >= RUN_PULL_FULL) {
        return full;
    }
    return percent <= 0 ? 1.0f : 1.0f + (full - 1.0f) * (float)percent / (float)RUN_PULL_FULL;
}

int run_pull_drain(int percent, int full) {
    if (percent >= RUN_PULL_FULL) {
        return full;
    }
    return percent <= 0 ? 0 : (full * percent + RUN_PULL_FULL - 1) / RUN_PULL_FULL;
}
