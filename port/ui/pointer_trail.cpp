// The ghosts a moving pointer leaves (port/ui/pointer_trail.hpp)
#include "pointer_trail.hpp"

#include <algorithm>
#include <cmath>

namespace ui {
namespace {

constexpr double trail_s = 0.11;     // how long ago the last ghost was
constexpr double break_s = 0.10;     // not shown for so long: a new trail
constexpr float apart = 7.0f;        // from ghost to ghost, in HUD pixels
constexpr float trail_longest = 39;  // (a fast sweep leaves no more than a slower one: five ghosts)

} // namespace

std::vector<Ghost> PointerTrail::step(float x, float y, double now_s) {
    if (!places_.empty() && now_s - places_.back().when_s > break_s) {
        places_.clear();
    }
    places_.push_back({x, y, now_s});
    while (now_s - places_.front().when_s > trail_s) {
        places_.pop_front();
    }

    // back along the way it came, a ghost each time it is far enough from the last
    std::vector<Ghost> ghosts;
    float next = apart, gone = 0;
    for (size_t i = places_.size() - 1; i > 0 && next < trail_longest; i--) {
        const Place &to = places_[i], &from = places_[i - 1];
        const float length = std::hypot(to.x - from.x, to.y - from.y);
        while (gone + length >= next && next < trail_longest) {
            const float part = (next - gone) / length;
            const double age_s = now_s - (to.when_s + (from.when_s - to.when_s) * part);
            ghosts.push_back({to.x + (from.x - to.x) * part - x, to.y + (from.y - to.y) * part - y,
                              std::clamp(float(1 - age_s / trail_s), 0.0f, 1 - next / trail_longest)});
            next += apart;
        }
        gone += length;
    }
    std::reverse(ghosts.begin(), ghosts.end());
    return ghosts;
}

} // namespace ui
