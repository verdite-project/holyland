/* port/sdk/wii_pointer.c and port/sdk/wii_swing.c: where a Wii Remote points, and a swing as one press.

     wii_pointer_test */
#include <math.h>
#include <stdio.h>

#include "port/wii_pointer.h"
#include "port/wii_swing.h"

#define STEP_S 0.0056f /* (180 reports a second) */

static int failed, checked;

static void check(const char *what, int ok) {
    checked++;
    failed += !ok;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

/* The bar's lights about (x, y) of the camera's picture, 200 apart, the remote rolled by roll_rad */
static WiiReading seen_at(float x, float y, float roll_rad) {
    WiiReading r = {.acceleration_g = {sinf(roll_rad), 0, cosf(roll_rad)}};
    const float dx = 100 * cosf(roll_rad), dy = 100 * sinf(roll_rad);

    r.lights[0] = (WiiLight){1, (int)lroundf(x + dx), (int)lroundf(y + dy)};
    r.lights[1] = (WiiLight){1, (int)lroundf(x - dx), (int)lroundf(y - dy)};
    return r;
}

static void run(WiiPointer *p, WiiReading r, int swung, float seconds) {
    for (float t = 0; t < seconds; t += STEP_S) {
        wii_pointer_update(p, &r, WII_BAR_BELOW, swung, STEP_S);
    }
}

static WiiPointer settled(float x, float y, float roll_rad) {
    WiiPointer p = {0};

    run(&p, seen_at(x, y, roll_rad), 0, 1);
    return p;
}

static void pointing(void) {
    const WiiPointer middle = settled(512, 384 - 130, 0), left = settled(812, 384 - 130, 0);
    const WiiPointer none = {0};
    WiiPointer above = {0};
    WiiReading r = seen_at(512, 384 + 130, 0);

    check("nothing seen, nothing shown", !none.shown && wii_pointer_stick(&none, 25).x == 0);
    check("the middle", middle.shown && fabsf(middle.place.x) < 0.01f && fabsf(middle.place.y) < 0.01f);
    check("the lights to the right: the hand to the left", fabsf(left.place.x + 1) < 0.02f);
    for (int i = 0; i < 200; i++) {
        wii_pointer_update(&above, &r, WII_BAR_ABOVE, 0, STEP_S);
    }
    check("a bar above the screen", fabsf(above.place.y) < 0.01f);
}

static void rolled(void) {
    /* the hand rolled about where it points: the picture turns about the camera's middle */
    const float x = 200, y = -130;
    int same = 1;

    for (float roll = -1.2f; roll <= 1.2f; roll += 0.3f) {
        const WiiPointer p = settled(512 + x * cosf(roll) - y * sinf(roll), 384 + y * cosf(roll) + x * sinf(roll), roll);

        same = same && fabsf(p.place.x + x / 300) < 0.03f && fabsf(p.place.y) < 0.03f;
    }
    check("rolling the hand moves nothing", same);
}

static void lost(void) {
    WiiPointer p = settled(700, 300, 0);
    const WiiPlace was = p.place;
    WiiReading one = seen_at(700, 300, 0), none = {.acceleration_g = {0, 0, 1}};

    one.lights[0].seen = 0;
    run(&p, one, 0, 1);
    check("one light is enough", p.shown && fabsf(p.place.x - was.x) < 0.02f && fabsf(p.place.y - was.y) < 0.02f);
    run(&p, none, 0, 0.2f);
    check("none: it stays a moment", p.shown && fabsf(p.place.x - was.x) < 0.02f);
    run(&p, none, 0, 0.2f);
    check("and is gone", !p.shown);

    p = settled(512, 254, 0);
    none.has_turning = 1;
    none.turning_deg_s = (WiiVector){9, 2, 9};
    for (float t = 0; t < 4; t += STEP_S) { /* (at rest, 9 degrees a second off) */
        WiiReading r = seen_at(512, 254, 0);

        r.has_turning = 1;
        r.turning_deg_s = none.turning_deg_s;
        wii_pointer_update(&p, &r, WII_BAR_BELOW, 0, STEP_S);
    }
    check("MotionPlus's zero is found", fabsf(wii_pointer_turning(&p, &none).z) < 0.5f);
    run(&p, none, 0, 1);
    check("with it, out of sight and still, it keeps its place", p.shown && fabsf(p.place.x) < 0.05f);
    none.turning_deg_s.z = 9 - 60;
    run(&p, none, 0, 0.2f);
    check("and turning right moves it right", p.place.x > 0.5f);
}

static void steady(void) {
    WiiPointer p = settled(512, 254, 0);
    float most = 0;

    for (int i = 0; i < 400; i++) {
        WiiReading r = seen_at(512 + (i % 3 - 1) * 2.0f, 254, 0);

        wii_pointer_update(&p, &r, WII_BAR_BELOW, 0, STEP_S);
        most = fmaxf(most, fabsf(p.place.x));
    }
    check("a trembling light barely moves it", most < 0.003f);
    run(&p, seen_at(312, 254, 0), 0, 0.08f);
    check("a quick hand is followed at once", p.place.x > 0.55f);
}

static void turning(void) {
    const WiiPointer calm = {.shown = 1, .place = {0.24f, -0.2f}}, past = {.shown = 1, .place = {0.3f, 0}},
                     edge = {.shown = 1, .place = {1.0f, 0}}, corner = {.shown = 1, .place = {-1.5f, -1.5f}};
    const WiiPlace c = wii_pointer_stick(&corner, 25);

    check("calm in the middle", wii_pointer_stick(&calm, 25).x == 0 && wii_pointer_stick(&calm, 25).y == 0);
    check("just past it, just past the stick's rest", wii_pointer_stick(&past, 25).x > 0.15f &&
                                                          wii_pointer_stick(&past, 25).x < 0.3f);
    check("all the way at the edge", fabsf(wii_pointer_stick(&edge, 25).x - 1) < 0.001f);
    check("no further in a corner", c.x < 0 && c.y < 0 && hypotf(c.x, c.y) <= 1.001f);
}

static int presses(WiiSwung swung, WiiSwingSensitivity sensitivity, const float *pull_g, int count, int *moving) {
    WiiSwing swing = {0};
    int pressed = 0, was = 0;

    for (int i = 0; i < count; i++) {
        const int down = wii_swing_update(&swing, swung, sensitivity, (WiiVector){0, pull_g[i], 1}, NULL, STEP_S);

        pressed += down && !was;
        was = down;
    }
    *moving = wii_swing_moving(&swing);
    return pressed;
}

static void swinging(void) {
    float pull[400] = {0};
    WiiSwing fast = {0};
    const WiiVector level = {0, 0, 1}, whip = {600, 0, 0}, aiming = {150, 0, 100};
    int moving;

    check("lying still: none", presses(WII_SWUNG_REMOTE, WII_SWING_HIGH, pull, 400, &moving) == 0 && !moving);
    for (int i = 0; i < 30; i++) {
        pull[20 + i] = 4 * sinf((float)i / 30 * 3.14f);  /* there, a check at the end, and back */
        pull[50 + i] = -4 * sinf((float)i / 30 * 3.14f);
    }
    check("a swing and its way back: one", presses(WII_SWUNG_REMOTE, WII_SWING_NORMAL, pull, 400, &moving) == 1);
    check("then the pointer is free again", !moving);
    for (int i = 0; i < 30; i++) {
        pull[200 + i] = pull[20 + i];
    }
    check("another, another", presses(WII_SWUNG_REMOTE, WII_SWING_NORMAL, pull, 400, &moving) == 2);
    check("off is off", presses(WII_SWUNG_REMOTE, WII_SWING_OFF, pull, 400, &moving) == 0);
    check("MotionPlus alone tells one", wii_swing_update(&fast, WII_SWUNG_REMOTE, WII_SWING_NORMAL, level, &whip, STEP_S));
    fast = (WiiSwing){0};
    check("and aiming is none", !wii_swing_update(&fast, WII_SWUNG_REMOTE, WII_SWING_HIGH, level, &aiming, STEP_S));
}

static void nunchuk_flicked(void) {
    float pull[400] = {0}, up[400] = {0};
    int moving;

    for (int i = 0; i < 400; i++) {
        pull[i] = 0.5f * sinf((float)i * 0.1f);
    }
    check("the Nunchuk jogged as its stick is pushed: none",
          presses(WII_SWUNG_NUNCHUK, WII_SWING_HIGH, pull, 400, &moving) == 0 && !moving);
    for (int i = 0; i < 400; i++) {
        pull[i] = 0;
    }
    for (int i = 0; i < 16; i++) { /* (a flick and its stop, cut off at what it can feel) */
        pull[20 + i] = pull[150 + i] = fminf(4 * sinf((float)i / 16 * 3.14f), 2.5f);
        pull[36 + i] = pull[166 + i] = fmaxf(-4 * sinf((float)i / 16 * 3.14f), -2.5f);
    }
    check("flicked twice: two, even at Low", presses(WII_SWUNG_NUNCHUK, WII_SWING_LOW, pull, 400, &moving) == 2);
    up[20] = up[21] = up[22] = 2.5f;
    check("lighter than the remote needs", presses(WII_SWUNG_NUNCHUK, WII_SWING_NORMAL, up, 400, &moving) == 1 &&
                                               presses(WII_SWUNG_REMOTE, WII_SWING_NORMAL, up, 400, &moving) == 0);
}

int main(void) {
    WiiPointer p;

    pointing();
    rolled();
    lost();
    steady();
    turning();
    swinging();
    nunchuk_flicked();
    p = settled(512, 254, 0);
    run(&p, seen_at(100, 600, 0), 1, 0.3f);
    check("swung, the pointer is left alone", fabsf(p.place.x) < 0.01f);
    printf("%d checked, %d failed\n", checked, failed);
    return failed != 0;
}
