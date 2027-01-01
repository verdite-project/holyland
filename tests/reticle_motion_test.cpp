// port/ui/reticle_motion.cpp and port/platform/player_action.c: the reticle follows the magic gauge, flashes at a cast, strikes
// with an attack, points the way the view turns, is gone without play, takes
// the school's colour, and what the game tells comes back whole
#include "reticle_motion.hpp"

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

PortPlayerAction state(float magic, PortSchool school = PORT_SCHOOL_WATER, bool affordable = true, uint8_t casts = 0) {
    return {0, 0, casts, 1, 1.0f, magic, school, affordable, 0};
}

// Steps at a rate until `seconds` have gone by, a game frame told at each
ui::ReticleLook after(ui::ReticleMotion &motion, PortPlayerAction action, double &now, double seconds, double rate,
                      ui::Way turn = {}) {
    ui::ReticleLook look;
    for (int i = 0; i < int(std::lround(seconds * rate)); i++) {
        action.frames++;
        look = motion.step(action, turn, now += 1 / rate);
    }
    return look;
}

void told_comes_back() {
    PortPlayerAction a = port_player_action();
    CHECK(a.school == PORT_SCHOOL_NONE && a.magic == 0 && !a.in_control);
    port_player_action_set({255, 254, 253, 1, 1.0f, 1.0f, PORT_SCHOOL_DARK, 1, 1});
    a = port_player_action();
    CHECK(a.frames == 255 && a.attacks == 254 && a.casts == 253 && a.in_control == 1 && a.power == 1.0f && a.magic == 1.0f);
    CHECK(a.school == PORT_SCHOOL_DARK && a.affordable == 1 && a.held == 1);
    port_player_action_set({1, 2, 3, 0, 0.25f, 0.5f, PORT_SCHOOL_FIRE, 0, 0});
    a = port_player_action();
    CHECK(a.frames == 1 && a.attacks == 2 && a.casts == 3 && !a.in_control && !a.affordable && !a.held);
    CHECK(std::fabs(a.power - 0.25f) < 1e-3f && std::fabs(a.magic - 0.5f) < 1e-3f && a.school == PORT_SCHOOL_FIRE);
    port_player_action_set({0, 0, 0, 0, -3.0f, 9.0f, PORT_SCHOOL_FIRE, 0, 0});
    a = port_player_action();
    CHECK(a.power == 0 && a.magic == 1);
}

void attack_and_turn(double rate) {
    ui::ReticleMotion motion;
    double now = 5;
    ui::ReticleLook look = after(motion, state(1), now, 1, rate, {0.5f, -1});
    CHECK(look.strike == 0 && look.shown > 0.99f && std::fabs(look.turn.x - 0.5f) < 0.01f && look.turn.y < -0.99f);
    PortPlayerAction struck = state(1);
    struck.attacks = 1;
    look = motion.step(struck, {}, now += 1 / rate);
    CHECK(look.strike == 1);
    look = after(motion, struck, now, 1, rate);
    CHECK(look.strike < 0.01f && std::fabs(look.turn.x) < 0.01f);
}

void gone_without_play() {
    ui::ReticleMotion motion;
    double now = 0;
    PortPlayerAction a = state(1);
    CHECK(after(motion, a, now, 1, 60).shown > 0.99f);
    a.in_control = 0;
    CHECK(after(motion, a, now, 1, 60).shown < 0.01f);
    a.in_control = 1;
    CHECK(after(motion, a, now, 1, 60).shown > 0.99f);
    ui::ReticleLook look;
    for (int i = 0; i < 120; i++) { // (the game's frames stop, as in a load)
        look = motion.step(a, {}, now += 1 / 60.0);
    }
    CHECK(look.shown < 0.01f);
}

void cast_and_refill(double rate) {
    ui::ReticleMotion motion;
    double now = 100;
    ui::ReticleLook look = motion.step(state(1), {}, now);
    CHECK(look.fill == 1 && look.flash == 0); // (no flash at the start)
    look = motion.step(state(0, PORT_SCHOOL_WATER, true, 1), {}, now += 1 / rate);
    CHECK(look.flash == 1);
    look = after(motion, state(0, PORT_SCHOOL_WATER, true, 1), now, 1.0, rate);
    CHECK(look.flash < 0.01f && look.fill < 0.01f);
    look = after(motion, state(0.5f, PORT_SCHOOL_WATER, true, 1), now, 0.5, rate);
    CHECK(std::fabs(look.fill - 0.5f) < 0.01f);
    look = motion.step(state(1, PORT_SCHOOL_WATER, true, 1), {}, now += 1 / rate);
    CHECK(look.flash > 0.2f && look.flash < 0.9f); // (ready again: a small one)
    look = after(motion, state(1, PORT_SCHOOL_WATER, true, 1), now, 1.0, rate);
    CHECK(look.fill > 0.99f && look.flash < 0.01f);
}

void colours() {
    ui::ReticleMotion motion;
    double now = 0;
    ui::ReticleLook look = motion.step(state(1, PORT_SCHOOL_FIRE), {}, now);
    CHECK(look.tint[0] > look.tint[2]);
    look = after(motion, state(1, PORT_SCHOOL_WATER), now, 1, 60);
    CHECK(look.tint[2] > look.tint[0]);
    const float bright = look.tint[2];
    look = after(motion, state(1, PORT_SCHOOL_WATER, false), now, 1, 60); // (no MP)
    CHECK(look.tint[2] < bright / 2);
    look = after(motion, state(1, PORT_SCHOOL_NONE, false), now, 1, 60);
    CHECK(look.fill < 0.01f);
}

void held_stays_lit() {
    ui::ReticleMotion motion;
    double now = 0;
    PortPlayerAction s = state(0, PORT_SCHOOL_FIRE);
    s.held = 1;
    motion.step(s, {}, now);
    const ui::ReticleLook look = after(motion, s, now, 2, 60);
    CHECK(look.flash > 0.4f && look.flash < 0.7f);
}
} // namespace

int main() {
    told_comes_back();
    for (double rate : {30.0, 60.0, 1000.0}) {
        cast_and_refill(rate);
        attack_and_turn(rate);
    }
    colours();
    held_stays_lit();
    gone_without_play();
    std::printf(failures != 0 ? "%d failed\n" : "reticle_motion: all passed\n", failures);
    return failures != 0;
}
