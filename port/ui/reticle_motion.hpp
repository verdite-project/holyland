// How a Wii Remote's reticle moves with the play: what the game tells once a game frame (port/player_action.h) made into a
// look for each picture shown. An attack strikes it, the way the view turns points from it, the magic gauge fills it in the
// colour of the spell in hand, and a cast flashes it. It is gone while the player has no control. Unit tested
// (tests/reticle_motion_test.cpp).
#pragma once

#include <array>

#include "port/player_action.h"

namespace ui {

// A way across the picture, each axis -1 to 1, y down
struct Way {
    float x = 0, y = 0;
};

struct ReticleLook {
    float shown = 1;                       // 0: gone
    float strike = 0;                      // 1: an attack just begun, falling to 0
    float power = 1;                       // the power gauge
    Way turn;                              // how fast the view turns
    float fill = 0;                        // how much of the magic gauge shows, 0 to 1
    float flash = 0;                       // 1: just cast, falling to 0
    float waver = 1;                       // as a flame does, about 1
    std::array<float, 3> tint = {0, 0, 0}; // the magic's colour, as bright as it is shown
};

class ReticleMotion {
public:
    // The look at a time on a clock of seconds that only goes forward
    ReticleLook step(const PortPlayerAction &action, Way turn, double now_s);

private:
    bool started_ = false;
    double last_s_ = 0, told_s_ = 0; // the last step; the last game frame told
    PortPlayerAction last_ = {};
    bool was_ready_ = false;
    float brightness_ = 0;
    std::array<float, 3> colour_ = {0, 0, 0};
    ReticleLook look_;
};

} // namespace ui
