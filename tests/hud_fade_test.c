/* The HUD's fade when idle (port/platform/hud_fade.c): down after a while, back on a wake, and shown again after a
   save state moves the vblank count either way (issue 413) */
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "port/hud_fade.h"

static int failures;
static uint64_t vblank;

#define CHECK(cond)                                                                                                  \
    do {                                                                                                             \
        if (!(cond)) {                                                                                               \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond);                                               \
            failures++;                                                                                              \
        }                                                                                                            \
    } while (0)

/* What hud_fade.c takes from the port */
uint64_t port_vblank_count(void);
uint64_t port_vblank_count(void) {
    return vblank;
}
void port_settings_changed(void);
void port_settings_changed(void) {
}

static int alpha_is(float alpha) {
    return fabsf(port_hud_fade_alpha() - alpha) < 0.001f;
}

static void check_fades_then_wakes(void) {
    port_hud_fade_wake();
    vblank += 60;
    CHECK(alpha_is(1.0f));
    vblank += 600;
    CHECK(alpha_is(0.0f));
    port_hud_fade_wake();
    CHECK(alpha_is(0.0f)); /* it climbs from where it was */
    vblank += 60;
    CHECK(alpha_is(1.0f));
}

/* A state loaded while the HUD is faded, whose vblank count is `count` */
static void check_state_loaded(uint64_t count) {
    vblank += 600;
    CHECK(alpha_is(0.0f));
    port_hud_fade_wake(); /* (climbing as the state is loaded: the climb's vblank is the one left behind) */
    vblank = count;
    port_hud_fade_restart();
    CHECK(alpha_is(1.0f));
    check_fades_then_wakes();
}

int main(void) {
    vblank = 100000;
    port_hud_fade_set(PORT_HUD_FADE_HIDE);
    check_fades_then_wakes();
    check_state_loaded(2000);
    check_state_loaded(500000);
    check_state_loaded(0);
    if (failures == 0) {
        printf("hud_fade_test: ok\n");
    }
    return failures != 0;
}
