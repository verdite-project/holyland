// port/ui/pointer_trail.cpp: a moving pointer's ghosts are behind it, along the way it came, and a still one has none
#include "pointer_trail.hpp"

#include <cmath>
#include <cstdio>

namespace {
int failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: %s\\n", __FILE__, __LINE__, #cond);                                                \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

// Moved right at a speed (HUD pixels a second) for half a second
std::vector<ui::Ghost> moved(ui::PointerTrail &trail, float speed, double rate) {
    std::vector<ui::Ghost> ghosts;
    for (int i = 0; i <= int(rate / 2); i++) {
        ghosts = trail.step(float(i / rate) * speed, 7, 10 + i / rate);
    }
    return ghosts;
}
} // namespace

int main() {
    for (double rate : {30.0, 120.0, 1000.0}) {
        ui::PointerTrail still, moving, fast;
        CHECK(moved(still, 0, rate).empty());
        const std::vector<ui::Ghost> ghosts = moved(moving, 200, rate);
        CHECK(ghosts.size() >= 2 && ghosts.size() <= 4); // (about the same at any rate)
        for (size_t i = 0; i < ghosts.size(); i++) {
            CHECK(ghosts[i].x < 0 && ghosts[i].y == 0 && ghosts[i].strength >= 0 && ghosts[i].strength <= 1);
            CHECK(i == 0 || (ghosts[i].x > ghosts[i - 1].x && ghosts[i].strength > ghosts[i - 1].strength));
        }
        const std::vector<ui::Ghost> swept = moved(fast, 1e6f, rate); // (no longer a trail for a fast sweep)
        CHECK(swept.size() == 5 && swept.front().x > -40 && swept.front().strength < swept.back().strength);
        // it stops: the ghosts catch up
        const float end = float(int(rate / 2) / rate) * 200;
        std::vector<ui::Ghost> last = ghosts;
        for (int i = 1; i <= int(rate / 4) + 1; i++) {
            last = moving.step(end, 7, 10.5 + i / rate);
        }
        CHECK(last.empty());
    }
    ui::PointerTrail trail;
    trail.step(0, 0, 1);
    CHECK(trail.step(300, 0, 2).empty()); // (away for a while: no streak to where it comes back)
    std::printf(failures != 0 ? "%d failed\n" : "pointer_trail: all passed\n", failures);
    return failures != 0;
}
