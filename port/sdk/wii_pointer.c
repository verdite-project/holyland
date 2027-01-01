/* Where the Wii Remote points: port/include/port/wii_pointer.h */
#include <math.h>

#include "port/wii_pointer.h"

#define CAMERA_WIDTH 1024.0f
#define CAMERA_HEIGHT 768.0f
#define CAMERA_UNITS_PER_DEG (CAMERA_WIDTH / 41.0f) /* (its view is about 41 degrees across) */
/* How far the lights move in the camera's picture as the pointer goes from the screen's middle to its edge: less than
   half the picture, so both are still seen with the pointer at an edge */
#define REACH_X 300.0f
#define REACH_Y 210.0f
#define BAR_OFFSET 130.0f    /* the bar is this far from the middle of the screen, pointed at from a usual seat */
#define HOLD_S 0.3f          /* unseen this long, without MotionPlus, the pointer is gone */
#define CARRY_S 3.0f         /* and this long with it, as it drifts */
#define NEAR_LIGHT 120.0f    /* a light alone is the one last seen within this */
#define LEAST_APART 20.0f    /* two lights nearer than this are one and its reflection */

#define STILL_DEG_S 4.0f     /* MotionPlus at rest: its reading within this of what it was lately ... */
#define STILL_AFTER_S 0.3f   /* ... for this long */
#define STILL_MOST_DEG_S 25.0f /* its zero is never further off */
#define LATELY_HZ 2.0f
#define ZERO_HZ 0.6f

/* The smoothing (a One Euro filter): heavy for a still hand, light for a moving one */
#define SMOOTH_HZ 1.6f
#define SMOOTH_HZ_PER_SPEED 3.5f
#define SPEED_HZ 2.0f

#define TWO_PI 6.28318531f
#define STICK_DEADZONE 0.16f /* (port/sdk/twin_stick.c's is 0.15: the turn starts where the calm zone ends) */

static float clamp(float v, float most) {
    return v < -most ? -most : v > most ? most : v;
}

static float follow_share(float hz, float elapsed_s) {
    const float r = TWO_PI * hz * elapsed_s;

    return r / (r + 1.0f);
}

/* One axis of the filter: the place moved toward `to`, its speed kept */
static void smooth(float *place, float *speed, float to, float elapsed_s) {
    *speed += follow_share(SPEED_HZ, elapsed_s) * ((to - *place) / elapsed_s - *speed);
    *place += follow_share(SMOOTH_HZ + SMOOTH_HZ_PER_SPEED * fabsf(*speed), elapsed_s) * (to - *place);
}

static float apart(WiiLight a, WiiLight b) {
    return hypotf((float)(a.x - b.x), (float)(a.y - b.y));
}

/* The bar's two lights: of those seen, the pair furthest apart. 0: fewer than two. */
static int find_pair(const WiiLight lights[WII_LIGHTS], WiiLight *first, WiiLight *second) {
    float most = LEAST_APART;
    int found = 0;

    for (int i = 0; i < WII_LIGHTS; i++) {
        for (int j = i + 1; j < WII_LIGHTS; j++) {
            if (lights[i].seen && lights[j].seen && apart(lights[i], lights[j]) >= most) {
                most = apart(lights[i], lights[j]);
                *first = lights[i];
                *second = lights[j];
                found = 1;
            }
        }
    }
    return found;
}

/* Which of two lights is on the camera's left: gravity says which way up the remote is when it is held on its side or
   over, where the picture alone could be either */
static int in_order(WiiLight first, WiiLight second, WiiVector g) {
    const float across = (float)(second.x - first.x) * g.z + (float)(second.y - first.y) * g.x;

    return across >= 0;
}

/* The middle of the bar in the camera's picture, from what is seen now; 0: nothing to go by */
static int find_middle(WiiPointer *p, const WiiReading *reading, float *x, float *y) {
    WiiLight a = {0}, b = {0};

    if (find_pair(reading->lights, &a, &b)) {
        const int ordered = in_order(a, b, reading->acceleration_g);

        p->left = ordered ? a : b;
        p->right = ordered ? b : a;
        p->half_x = (float)(p->right.x - p->left.x) / 2;
        p->half_y = (float)(p->right.y - p->left.y) / 2;
        *x = (float)(a.x + b.x) / 2;
        *y = (float)(a.y + b.y) / 2;
        return 1;
    }
    for (int i = 0; i < WII_LIGHTS; i++) {
        const WiiLight l = reading->lights[i];
        const float to_left = apart(l, p->left), to_right = apart(l, p->right);

        if (!l.seen || (p->half_x == 0 && p->half_y == 0) || fminf(to_left, to_right) > NEAR_LIGHT) {
            continue;
        }
        if (to_left <= to_right) {
            p->left = l;
            p->right = (WiiLight){1, l.x + (int)(2 * p->half_x), l.y + (int)(2 * p->half_y)};
        } else {
            p->right = l;
            p->left = (WiiLight){1, l.x - (int)(2 * p->half_x), l.y - (int)(2 * p->half_y)};
        }
        *x = (float)(p->left.x + p->right.x) / 2;
        *y = (float)(p->left.y + p->right.y) / 2;
        return 1;
    }
    return 0;
}

/* The bar's middle in the camera's picture, as a place on the screen */
static WiiPlace place_of(const WiiPointer *p, float x, float y, WiiBarPlace bar) {
    const float half = hypotf(p->half_x, p->half_y);
    const float cos_roll = half > 0 ? p->half_x / half : 1.0f, sin_roll = half > 0 ? p->half_y / half : 0.0f;
    const float dx = x - CAMERA_WIDTH / 2, dy = y - CAMERA_HEIGHT / 2;
    /* the picture turned back by the roll; the lights go the other way from the hand, left and right */
    const float level_x = dx * cos_roll + dy * sin_roll, level_y = dy * cos_roll - dx * sin_roll;
    const float from_bar = bar == WII_BAR_BELOW ? -BAR_OFFSET : BAR_OFFSET;
    const WiiPlace place = {clamp(-level_x / REACH_X, WII_POINTER_BEYOND),
                            clamp((level_y - from_bar) / REACH_Y, WII_POINTER_BEYOND)};

    return place;
}

static float most_of(WiiVector v) {
    return fmaxf(fabsf(v.x), fmaxf(fabsf(v.y), fabsf(v.z)));
}

static WiiVector minus(WiiVector a, WiiVector b) {
    const WiiVector v = {a.x - b.x, a.y - b.y, a.z - b.z};

    return v;
}

static void move_toward(WiiVector *v, WiiVector to, float share) {
    const WiiVector way = minus(to, *v);

    v->x += way.x * share;
    v->y += way.y * share;
    v->z += way.z * share;
}

/* MotionPlus's zero followed while the remote is still: its reading steady, and not far from none (each remote's zero
   is some degrees a second off, and wanders as it warms) */
static void find_zero(WiiPointer *p, WiiVector turning, float elapsed_s) {
    const int still = most_of(turning) < STILL_MOST_DEG_S && most_of(minus(turning, p->turning_lately)) < STILL_DEG_S;

    move_toward(&p->turning_lately, turning, follow_share(LATELY_HZ, elapsed_s));
    p->still_s = still ? p->still_s + elapsed_s : 0.0f;
    if (p->still_s >= STILL_AFTER_S) {
        move_toward(&p->turning_zero, p->turning_lately, follow_share(ZERO_HZ, elapsed_s));
    }
}

WiiVector wii_pointer_turning(const WiiPointer *p, const WiiReading *reading) {
    return minus(reading->turning_deg_s, p->turning_zero);
}

/* The place moved on by MotionPlus */
static void carry(WiiPointer *p, const WiiReading *reading, float elapsed_s) {
    const WiiVector t = wii_pointer_turning(p, reading);
    const float half = hypotf(p->half_x, p->half_y);
    const float cos_roll = half > 0 ? p->half_x / half : 1.0f, sin_roll = half > 0 ? p->half_y / half : 0.0f;
    const float right = -t.z * elapsed_s * CAMERA_UNITS_PER_DEG, down = -t.x * elapsed_s * CAMERA_UNITS_PER_DEG;

    p->place.x = clamp(p->place.x + (right * cos_roll - down * sin_roll) / REACH_X, WII_POINTER_BEYOND);
    p->place.y = clamp(p->place.y + (down * cos_roll + right * sin_roll) / REACH_Y, WII_POINTER_BEYOND);
}

void wii_pointer_update(WiiPointer *p, const WiiReading *reading, WiiBarPlace bar, int swung, float elapsed_s) {
    float x, y;

    if (!(elapsed_s > 0)) {
        return;
    }
    if (reading->has_turning) {
        find_zero(p, reading->turning_deg_s, elapsed_s);
    }
    if (swung) {
        p->speed = (WiiPlace){0, 0};
        return;
    }
    if (find_middle(p, reading, &x, &y)) {
        const WiiPlace to = place_of(p, x, y, bar);

        if (!p->shown) {
            p->place = to;
            p->speed = (WiiPlace){0, 0};
        } else {
            smooth(&p->place.x, &p->speed.x, to.x, elapsed_s);
            smooth(&p->place.y, &p->speed.y, to.y, elapsed_s);
        }
        p->shown = 1;
        p->unseen_s = 0;
        return;
    }
    p->unseen_s += elapsed_s;
    if (reading->has_turning && p->shown) {
        carry(p, reading, elapsed_s);
    }
    if (p->unseen_s > (reading->has_turning ? CARRY_S : HOLD_S)) {
        p->shown = 0;
    }
}

/* One axis of the stick, past the calm zone */
static float beyond_calm(float way, float calm) {
    const float out = (fminf(fabsf(way), 1.0f) - calm) / (1.0f - calm);

    return out <= 0.0f ? 0.0f : copysignf(out, way);
}

WiiPlace wii_pointer_stick(const WiiPointer *p, int calm_percent) {
    const float calm = (float)(calm_percent < WII_CALM_MIN   ? WII_CALM_MIN
                               : calm_percent > WII_CALM_MAX ? WII_CALM_MAX
                                                             : calm_percent) / 100.0f;
    WiiPlace way = {0, 0};
    float length, scale;

    if (!p->shown) {
        return way;
    }
    way = (WiiPlace){beyond_calm(p->place.x, calm), beyond_calm(p->place.y, calm)};
    length = hypotf(way.x, way.y);
    if (length <= 0.0f) {
        return way;
    }
    scale = (STICK_DEADZONE + (1.0f - STICK_DEADZONE) * fminf(length, 1.0f)) / length;
    way.x *= scale;
    way.y *= scale;
    return way;
}
