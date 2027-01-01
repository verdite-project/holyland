/* A swing of the Wii Remote or its Nunchuk as a press of a button: port/include/port/wii_swing.h */
#include <math.h>

#include "port/wii_swing.h"

#define PRESS_S 0.1f     /* long enough for a frame of the game's to see it */
#define CALM_AFTER_S 0.12f /* still this long ends a swing, so its way back is no other */
#define SETTLE_S 0.15f
#define CALM_SHARE 0.5f  /* still: under this much of what makes a swing */

/* What a swing takes: the pull beyond gravity, or the turning */
static const struct {
    float pull_g, turning_deg_s;
} least[WII_SWUNG_COUNT][WII_SWING_SENSITIVITY_COUNT] = {
    [WII_SWUNG_REMOTE] =
        {
            [WII_SWING_LOW] = {2.6f, 700.0f},
            [WII_SWING_NORMAL] = {1.9f, 500.0f},
            [WII_SWING_HIGH] = {1.3f, 350.0f},
        },
    [WII_SWUNG_NUNCHUK] = /* (flicked straight up it can tell no more than 1.5 beyond gravity) */
        {
            [WII_SWING_LOW] = {1.25f, 700.0f},
            [WII_SWING_NORMAL] = {1.0f, 500.0f},
            [WII_SWING_HIGH] = {0.7f, 350.0f},
        },
};

static float length(WiiVector v) {
    return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
}

static float down_to_zero(float left_s, float elapsed_s) {
    return left_s > elapsed_s ? left_s - elapsed_s : 0.0f;
}

int wii_swing_update(WiiSwing *swing, WiiSwung swung, WiiSwingSensitivity sensitivity, WiiVector acceleration_g,
                     const WiiVector *turning_deg_s, float elapsed_s) {
    float strength;

    if (sensitivity <= WII_SWING_OFF || sensitivity >= WII_SWING_SENSITIVITY_COUNT) {
        *swing = (WiiSwing){0};
        return 0;
    }
    strength = fabsf(length(acceleration_g) - 1.0f) / least[swung][sensitivity].pull_g;
    if (turning_deg_s != NULL) {
        strength = fmaxf(strength, length(*turning_deg_s) / least[swung][sensitivity].turning_deg_s);
    }
    swing->press_left_s = down_to_zero(swing->press_left_s, elapsed_s);
    swing->settle_left_s = down_to_zero(swing->settle_left_s, elapsed_s);
    if (strength >= 1.0f && !swing->swung) {
        swing->swung = 1;
        swing->press_left_s = PRESS_S;
    }
    swing->calm_s = strength < CALM_SHARE ? swing->calm_s + elapsed_s : 0.0f;
    if (swing->swung) {
        swing->settle_left_s = SETTLE_S;
        swing->swung = swing->calm_s < CALM_AFTER_S;
    }
    return swing->press_left_s > 0.0f;
}

int wii_swing_moving(const WiiSwing *swing) {
    return swing->swung || swing->settle_left_s > 0.0f;
}
