// The scene renderer's pictures between by pull (docs/plans/pull-pacing.md): kf4-pc makes a picture between whenever
// the GPU has room for it, as a game's renderer draws whenever it can, and of the moments gs.c offers it draws the one
// its picture will be shown nearest to. Nothing is left out for what it is predicted to cost, nothing held back to
// leave room for another picture, nothing retried: a GPU too slow for every moment offered shows as many as it draws.
// A game frame's own picture is always made, as before, and comes first: while the renderer is behind the game's
// vblanks no picture between is made (gives_way), so that a GPU with no time to spare draws the game's own pictures at
// its full speed, as at 30, and not the game slowed down to wait for pictures between.
//
// What is still estimated is only when a picture begun now is ready (the budget's measures, pcr_budget.h): it says
// which moment to draw, and how late to begin it so that the mouse's hand is taken as late as it can be. It never
// says whether one is drawn.
//
// KF4_SCN_PULL=0: the budget's admission as before (PictureBudget::admit), for comparing.
//
// Header only.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace pcr {

// The most pictures in flight on the GPU when kf4-pc begins a picture between: one, the picture before it. More
// queued would each wait for the one before, shown later than the moment they were drawn for.
constexpr uint64_t PULL_IN_FLIGHT_MOST = 1;

// The most vblanks' own pictures sent and not yet handed out while pictures between are made: the one the game, which
// runs up to a vblank ahead, has sent early. With one more waiting the renderer is behind; at three the game waits.
constexpr int PULL_BACKLOG_MOST = 1;

inline bool gives_way(int vblanks_waiting) {
    return vblanks_waiting > PULL_BACKLOG_MOST;
}

// What kf4-pc does with a picture between it has taken
enum class PullChoice : uint8_t {
    make,         // drawn now
    passed,       // its moment has gone: it would show the past
    later_nearer, // the moment offered after it is no later than this one would be ready: that one is drawn instead
    game_first,   // the renderer is behind the game: the game's next own picture instead (gives_way)
    later_due,    // (drawn when ready) the moment offered after it has come too: that one, the newer, is drawn instead
    count
};

// The picture between shown at shown_s, taken at now_s, ready at ready_at_s if begun now (after the GPU's work queued
// before it: PictureBudget::done_s); next_shown_s the next picture between offered behind it (0: none offered yet).
// All in port_wall_seconds.
inline PullChoice pull_choice(double now_s, double shown_s, double ready_at_s, double next_shown_s) {
    if (shown_s <= now_s) {
        return PullChoice::passed;
    }
    if (next_shown_s > shown_s && next_shown_s <= ready_at_s) {
        return PullChoice::later_nearer;
    }
    return PullChoice::make;
}

// Drawn when ready (port_video_draw_when_ready, the default above 60 a second): kf4-pc begins a picture between at its
// moment, once the GPU has room for it, and the window shows it as soon as it is drawn, as a game draws its next picture
// when the one before is handed over. A picture late for its moment is still made and shown late: none is left out
// for being late, so a slow picture never leaves a refresh without one. The only one not made is one whose next moment
// has come too by the time kf4-pc takes it: that one shows the newer world and is begun in its place.
inline PullChoice ready_choice(double now_s, double shown_s, double next_shown_s) {
    if (next_shown_s > shown_s && next_shown_s <= now_s) {
        return PullChoice::later_due;
    }
    return PullChoice::make;
}

// Whether pictures between are worth asking for at all. Where they give way so often that fewer pictures are made than
// the game's own 30 a second (above 60 a second only pictures between are shown), they rest, and the game's own are
// shown instead: evenly, at their full rate. After a rest they are tried again; one that fails soon doubles the next.
// All in port_wall_seconds. One thread's.
class BetweenRest {
public:
    static constexpr double WINDOW_S = 0.5;       // (judged over)
    static constexpr size_t MADE_LEAST = 14;      // (pictures in it: 28 a second)
    static constexpr double REST_FIRST_S = 1.0, REST_MOST_S = 16.0;
    static constexpr double HELD_S = 4.0;         // (tried this long without a rest: the next is a first one)

    bool resting(double now_s) const {
        return now_s < rest_until_s_;
    }
    void made(double now_s) {
        made_at_s_[next_] = now_s;
        next_ = (next_ + 1) % MADE_LEAST;
    }
    // A picture between gave way to the game's own
    void gave_way(double now_s) {
        if (resting(now_s)) {
            return;
        }
        if (now_s - gave_way_s_ > WINDOW_S || tried_from_s_ < rest_until_s_) {
            tried_from_s_ = now_s; // (the first in a while, or since a rest: judged over a window from here)
        }
        gave_way_s_ = now_s;
        // (made_at_s_[next_] the oldest kept: MADE_LEAST pictures ago)
        if (now_s - tried_from_s_ < WINDOW_S || now_s - made_at_s_[next_] <= WINDOW_S) {
            return;
        }
        rest_s_ = now_s - rest_until_s_ > HELD_S ? REST_FIRST_S : std::min(rest_s_ * 2, REST_MOST_S);
        rest_until_s_ = now_s + rest_s_;
    }

private:
    std::array<double, MADE_LEAST> made_at_s_{};
    size_t next_ = 0;
    double tried_from_s_ = 0, gave_way_s_ = -1e9, rest_until_s_ = 0, rest_s_ = REST_FIRST_S;
};

} // namespace pcr
