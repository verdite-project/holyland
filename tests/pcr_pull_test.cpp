// The scene renderer's pictures between by pull (port/gs/pc/pcr_pull.h): a picture is made unless its moment has
// passed or the next moment offered is no later than it would be ready; and, over a run of moments on a GPU slower than
// they come, as many are made as the GPU draws, none of them for a moment already gone.
#include "pcr_pull.h"

#include <cmath>
#include <cstdio>

using namespace pcr;

namespace {

int failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

void choices() {
    // ready before its moment: made, whatever comes after it
    CHECK(pull_choice(10.0, 10.010, 10.005, 0) == PullChoice::make);
    CHECK(pull_choice(10.0, 10.010, 10.005, 10.014) == PullChoice::make);
    // ready after its moment, nothing offered after it: made all the same (shown late rather than not at all)
    CHECK(pull_choice(10.0, 10.004, 10.010, 0) == PullChoice::make);
    // ready after its moment, and after the next one's too: the next one instead
    CHECK(pull_choice(10.0, 10.004, 10.010, 10.008) == PullChoice::later_nearer);
    // ready after its moment but before the next one's: made
    CHECK(pull_choice(10.0, 10.004, 10.010, 10.012) == PullChoice::make);
    // its moment gone, or now
    CHECK(pull_choice(10.0, 9.999, 10.001, 0) == PullChoice::passed);
    CHECK(pull_choice(10.0, 10.0, 10.001, 10.004) == PullChoice::passed);
    // a next moment that is not after it (a new frame's, or none told) does not count
    CHECK(pull_choice(10.0, 10.004, 10.010, 10.004) == PullChoice::make);
    CHECK(pull_choice(10.0, 10.004, 10.010, 9.0) == PullChoice::make);
}

// Moments every 1/240 s, a GPU that takes 10 ms a picture: kf4-pc takes each moment in turn when the GPU is done with
// the one before, as pull_between does. As many are made as 10 ms pictures fit, each begun before its moment.
void slow_gpu() {
    const double step = 1.0 / 240.0, cost = 0.010;
    double gpu_free = 0;
    int made = 0, passed = 0, nearer = 0;
    for (int i = 0; i < 240; i++) {
        const double shown = 0.050 + i * step, next = shown + step;
        const double now = gpu_free; // (begun once the GPU has room)
        switch (pull_choice(now, shown, now + cost, i + 1 < 240 ? next : 0)) {
        case PullChoice::make:
            CHECK(now < shown);
            gpu_free = now + cost;
            made++;
            break;
        case PullChoice::passed:
            passed++;
            break;
        case PullChoice::later_nearer:
        case PullChoice::later_due:
            nearer++;
            break;
        case PullChoice::game_first:
        case PullChoice::count:
            CHECK(false); // (gives_way's, not pull_choice's)
            break;
        }
    }
    // about a second of moments, 10 ms each: about 100 made
    CHECK(made >= 95 && made <= 105);
    CHECK(made + passed + nearer == 240);
}

// Drawn when ready: made unless the next moment has come too by the time kf4-pc takes it
void ready_choices() {
    // its moment come, the next not yet: made, however late it will be ready
    CHECK(ready_choice(10.005, 10.004, 10.008) == PullChoice::make);
    CHECK(ready_choice(10.004, 10.004, 0) == PullChoice::make);
    // taken after the next moment too: the next, newer, instead
    CHECK(ready_choice(10.009, 10.004, 10.008) == PullChoice::later_due);
    CHECK(ready_choice(10.008, 10.004, 10.008) == PullChoice::later_due);
    // a next moment that is not after it (a new frame's, or none told) does not count
    CHECK(ready_choice(10.009, 10.004, 10.004) == PullChoice::make);
    CHECK(ready_choice(10.009, 10.004, 0) == PullChoice::make);
}

// A player's case (F8 flashes, 2026-12-08): a 120 Hz screen, a moment each refresh, each game frame's first picture
// between 12 ms of GPU (the frame's own work before it) and the others 3 ms: 21 ms in each 33. Each picture is begun at
// its moment once the GPU has room and goes to the first refresh after it is done (vsync's queue, one a refresh), the
// pictures timed ahead_s before their refresh. Drawn when ready, every moment is made and no refresh goes without a new
// picture: the slow picture is shown late by its own lateness, and the cheap ones after it catch up.
void game_frame_heavy() {
    const double refresh = 1.0 / 120.0, ahead = 0.016, start = 0.1;
    double gpu_free = 0;
    long last_slot = -1;
    int made = 0, empty = 0;
    for (int i = 0; i < 480; i++) {
        const double moment = start + i * refresh, next = moment + refresh;
        const double now = moment > gpu_free ? moment : gpu_free;
        if (ready_choice(now, moment, next) != PullChoice::make) {
            continue;
        }
        const double done = now + (i % 4 == 0 ? 0.012 : 0.003);
        gpu_free = done;
        long slot = long(std::ceil((done - start - ahead) / refresh - 1e-9));
        slot = slot > last_slot + 1 ? slot : last_slot + 1;
        if (last_slot >= 0) {
            empty += int(slot - last_slot - 1);
        }
        last_slot = slot;
        made++;
    }
    CHECK(made == 480);
    CHECK(empty == 0);
}

// Issue 397: 60 a second on a GPU that takes cost a picture: a game frame every second vblank, a picture between at the
// other, the game stopped while three vblanks wait. Returns the game's speed (1: full).
double game_speed(double cost, bool give_way) {
    const double vblank = 1.0 / 60.0;
    double gpu_free = 0, now = 0;    // (when the GPU is done with what it was given; the game's time)
    double done[4] = {0, 0, 0, 0};   // (when the last vblanks' pictures are done, the newest last)
    const int vblanks = 600;
    for (int i = 0; i < vblanks; i++) {
        now += vblank;
        int waiting = 1; // (this one)
        for (double d : done) {
            waiting += d > now ? 1 : 0;
        }
        const bool between = i % 2 == 1;
        if (!between || !(give_way && gives_way(waiting))) {
            gpu_free = (gpu_free > now ? gpu_free : now) + cost;
        }
        for (int k = 0; k < 3; k++) {
            done[k] = done[k + 1];
        }
        done[3] = gpu_free;
        now = done[1] > now ? done[1] : now; // (at most two behind)
    }
    return vblanks * vblank / now;
}

void game_first() {
    CHECK(!gives_way(0));
    CHECK(!gives_way(1)); // (the vblank sent ahead of its time)
    CHECK(gives_way(2));
    // time for every picture: nothing changes
    CHECK(game_speed(0.010, true) > 0.99 && game_speed(0.010, false) > 0.99);
    // time for the game's own alone: the game slowed to wait for the pictures between, and not once they give way
    CHECK(game_speed(0.025, false) < 0.75);
    CHECK(game_speed(0.025, true) > 0.97);
}

// The pictures between rest where giving way leaves fewer than the game's own 30 a second, and only there
void rests() {
    // a run of moments every 1/144 s, a picture made at every made_each-th, the others giving way; when it first rests
    auto first_rest_s = [](BetweenRest &rest, double from_s, double to_s, int made_each) {
        for (int i = 0; from_s + i / 144.0 < to_s; i++) {
            const double now = from_s + i / 144.0;
            if (rest.resting(now)) {
                return now;
            }
            if (i % made_each == 0) {
                rest.made(now);
            } else {
                rest.gave_way(now);
            }
        }
        return -1.0;
    };
    BetweenRest enough; // (48 a second)
    CHECK(first_rest_s(enough, 100, 110, 3) < 0);
    BetweenRest few; // (18 a second): judged for half a second, then a rest of a second
    const double first = first_rest_s(few, 100, 110, 8);
    CHECK(first > 100.49 && first < 100.6);
    CHECK(few.resting(first + 0.9) && !few.resting(first + 1.1));
    // tried again and failing again: twice as long
    const double second = first_rest_s(few, first + 1.1, first + 9, 8);
    CHECK(second > first + 1.55 && second < first + 1.75);
    CHECK(few.resting(second + 1.9) && !few.resting(second + 2.1));
    // keeping up for a while, then not: a first rest again
    CHECK(first_rest_s(few, second + 2.1, second + 10, 1) < 0);
    const double third = first_rest_s(few, second + 10, second + 20, 8);
    CHECK(third > 0 && few.resting(third + 0.9) && !few.resting(third + 1.1));
    // one picture giving way now and then, the rate low for another reason (nothing asked): no rest
    BetweenRest idle;
    for (int i = 0; i < 20; i++) {
        idle.gave_way(100 + i * 1.0);
        CHECK(!idle.resting(100 + i * 1.0));
    }
}

} // namespace

int main() {
    rests();
    game_first();
    choices();
    slow_gpu();
    ready_choices();
    game_frame_heavy();
    if (failures) {
        std::printf("%d failures\n", failures);
        return 1;
    }
    std::printf("pcr_pull: ok\n");
    return 0;
}
