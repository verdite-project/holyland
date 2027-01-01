// The ghosts a moving pointer leaves behind it: where it was a moment ago, fainter the longer ago and the further, a few at most. A still pointer has
// none. Unit tested (tests/pointer_trail_test.cpp).
#pragma once

#include <deque>
#include <vector>

namespace ui {

struct Ghost {
    float x, y;     // from the pointer, in HUD pixels
    float strength; // 1 at the pointer, down to 0 at the trail's end
};

class PointerTrail {
public:
    // The pointer is at x, y (HUD pixels) at a time on a clock of seconds that only goes forward. Its ghosts, the oldest
    // first
    std::vector<Ghost> step(float x, float y, double now_s);

private:
    struct Place {
        float x, y;
        double when_s;
    };
    std::deque<Place> places_; // the oldest first
};

} // namespace ui
