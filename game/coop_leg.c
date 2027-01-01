/* coop_leg.c: PC-only. (game/coop_leg.h) */
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "coop_leg.h"

#define TINY 1.0e-4f
#define STRAIGHTEST 0.998f /* of the leg's length: a knee never locks */

static float dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static void between(const float from[3], const float to[3], float out[3]) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = to[i] - from[i];
    }
}

/* to a unit's length; returns the length it had, and leaves one too short as it is */
static float unit(float v[3]) {
    float length = sqrtf(dot(v, v));
    int i;

    for (i = 0; i < 3 && length > TINY; i++) {
        v[i] /= length;
    }
    return length;
}

/* what of v is square to the unit vector along, a unit long; 0 when there is none */
static int square_to(const float along[3], const float v[3], float out[3]) {
    float part = dot(along, v);
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = v[i] - part * along[i];
    }
    return unit(out) > TINY;
}

/* Turns a bone's axes by what takes the way it points and its hinge to new ones; each pair is square, of units */
static void turn_bone(float bone[16], const float way[3], const float hinge[3], const float new_way[3], const float new_hinge[3]) {
    float side[3], new_side[3];
    size_t row;
    int i;

    cross(way, hinge, side);
    cross(new_way, new_hinge, new_side);
    for (row = 0; row < 3; row++) {
        float *axis = bone + row * 4;
        float a = dot(axis, way), b = dot(axis, hinge), c = dot(axis, side);
        for (i = 0; i < 3; i++) {
            axis[i] = a * new_way[i] + b * new_hinge[i] + c * new_side[i];
        }
    }
}

void CoopLeg_KneeWay(const float thigh[16], const float shin[16], const float foot[16], float way[3]) {
    float line[3], knee[3], part;
    int i;

    between(thigh + 12, foot + 12, line);
    between(thigh + 12, shin + 12, knee);
    memset(way, 0, 3 * sizeof(float));
    if (unit(line) > TINY) {
        part = dot(knee, line);
        for (i = 0; i < 3; i++) {
            way[i] = knee[i] - part * line[i];
        }
    }
}

void CoopLeg_Reach(float thigh[16], float shin[16], float foot[16], const float ankle[3], const float knee_way[3]) {
    float upper[3], lower[3], line[3], out[3], hinge[3], thigh_hinge[3], shin_hinge[3], new_upper[3], new_lower[3];
    float upper_length, lower_length, distance, along, aside;
    int i;

    between(thigh + 12, shin + 12, upper);
    between(shin + 12, foot + 12, lower);
    between(thigh + 12, ankle, line);
    upper_length = unit(upper);
    lower_length = unit(lower);
    distance = unit(line);
    if (upper_length < TINY || lower_length < TINY || distance < TINY || !square_to(line, knee_way, out) ||
        !square_to(upper, thigh, thigh_hinge) || !square_to(lower, shin, shin_hinge)) { /* (the knee turns about its x axis) */
        return;
    }
    distance = fminf(distance, (upper_length + lower_length) * STRAIGHTEST);
    distance = fmaxf(distance, fabsf(upper_length - lower_length) + 1.0f);
    along = (upper_length * upper_length - lower_length * lower_length + distance * distance) / (2.0f * distance);
    aside = sqrtf(fmaxf(0.0f, upper_length * upper_length - along * along));
    for (i = 0; i < 3; i++) {
        new_upper[i] = line[i] * along + out[i] * aside;
        new_lower[i] = line[i] * distance - new_upper[i];
    }
    unit(new_upper);
    unit(new_lower);
    cross(out, line, hinge); /* (square to both bones: they lie in the plane of out and line) */
    turn_bone(thigh, upper, thigh_hinge, new_upper, hinge);
    turn_bone(shin, lower, shin_hinge, new_lower, hinge);
    for (i = 0; i < 3; i++) {
        shin[12 + i] = thigh[12 + i] + new_upper[i] * upper_length;
        foot[12 + i] = shin[12 + i] + new_lower[i] * lower_length;
    }
}
