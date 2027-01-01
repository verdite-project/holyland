// How the reticle moves with the play (port/ui/reticle_motion.hpp)
#include "reticle_motion.hpp"

#include <algorithm>
#include <cmath>

namespace ui {
namespace {

using Colour = std::array<float, 3>;

// The schools' colours, in their order
constexpr std::array<Colour, PORT_SCHOOL_COUNT> school_colours = {{
    {1.00f, 0.34f, 0.06f}, // fire
    {0.82f, 0.58f, 0.18f}, // earth
    {0.40f, 0.85f, 0.50f}, // wind
    {0.18f, 0.50f, 1.00f}, // water
    {1.00f, 0.92f, 0.62f}, // light
    {0.58f, 0.24f, 0.92f}, // dark
}};

constexpr float fill_s = 0.03f, colour_s = 0.12f, flash_s = 0.13f; // how long each takes, about
constexpr float shown_s = 0.07f, strike_s = 0.10f, power_s = 0.04f, turn_s = 0.05f;
constexpr float longest_step_s = 0.25f;
constexpr double untold_s = 0.3; // no game frame for so long: a load, or a menu
constexpr float ready_flash = 0.4f; // as the gauge comes to be full
constexpr float held_flash = 0.55f, held_flicker = 0.1f, held_flicker_rate = 23.0f; // (radians a second)
constexpr float bright_ready = 1.0f, bright_filling = 0.7f, bright_no_mp = 0.3f;

// A flame's unsteadiness: two slow waves that do not keep time with each other
float waver_at(double now_s) {
    return 1 + 0.05f * float(std::sin(now_s * 9.1)) + 0.04f * float(std::sin(now_s * 14.7));
}

float toward(float from, float to, float step_s, float takes_s) {
    return to + (from - to) * std::exp(-step_s / takes_s);
}

float brightness_of(const PortPlayerAction &action) {
    if (!action.affordable) {
        return bright_no_mp;
    }
    return action.magic >= 1 ? bright_ready : bright_filling;
}

} // namespace

ReticleLook ReticleMotion::step(const PortPlayerAction &action, Way turn, double now_s) {
    const bool in_hand = action.school < PORT_SCHOOL_COUNT;
    const bool ready = in_hand && action.affordable && action.magic >= 1;
    const Colour colour = in_hand ? school_colours[action.school] : colour_;
    if (!started_ || action.frames != last_.frames) {
        told_s_ = now_s;
    }

    ReticleLook aim; // what it comes to be
    aim.shown = action.in_control && now_s - told_s_ < untold_s ? 1.0f : 0.0f;
    aim.power = action.power;
    aim.turn = turn;
    aim.fill = in_hand ? action.magic : 0;
    if (!started_) {
        started_ = true;
        look_ = aim;
        look_.shown = 0;
        colour_ = colour;
        brightness_ = brightness_of(action);
    } else {
        const float step_s = std::clamp(float(now_s - last_s_), 0.0f, longest_step_s);
        look_.shown = toward(look_.shown, aim.shown, step_s, shown_s);
        look_.strike = action.attacks != last_.attacks ? 1 : toward(look_.strike, 0, step_s, strike_s);
        look_.power = toward(look_.power, aim.power, step_s, power_s);
        look_.turn = {toward(look_.turn.x, turn.x, step_s, turn_s), toward(look_.turn.y, turn.y, step_s, turn_s)};
        look_.fill = toward(look_.fill, aim.fill, step_s, fill_s);
        look_.flash = toward(look_.flash, 0, step_s, flash_s);
        brightness_ = toward(brightness_, brightness_of(action), step_s, colour_s);
        for (size_t i = 0; i < colour.size(); i++) {
            colour_[i] = toward(colour_[i], colour[i], step_s, colour_s);
        }
        if (action.casts != last_.casts) {
            look_.flash = 1;
        } else if (ready && !was_ready_) {
            look_.flash = std::max(look_.flash, ready_flash);
        }
    }
    if (action.held) {
        look_.flash = std::max(look_.flash, held_flash + held_flicker * float(std::sin(now_s * held_flicker_rate)));
    }
    look_.waver = waver_at(now_s);
    last_s_ = now_s;
    last_ = action;
    was_ready_ = ready;
    look_.tint = {colour_[0] * brightness_, colour_[1] * brightness_, colour_[2] * brightness_};
    return look_;
}

} // namespace ui
