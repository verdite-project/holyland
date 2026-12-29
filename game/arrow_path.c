/* arrow_path.c: PC-only. See arrow_path.h. */
#include <math.h>

#include "arrow_path.h"

void arrow_path_fly(ArrowPath *path, int frames) {
    for (; frames > 0; frames--) {
        if (path->straight_frames < path->frame) {
            path->velocity[1] += path->gravity;
        }
        for (int i = 0; i < 3; i++) {
            path->position[i] += path->velocity[i];
        }
        path->frame++;
    }
}

/* Narrows [*enter, *leave] to where from + t * along lies between low and high; 0 when nothing is left */
static int clip(float from, float along, float low, float high, float *enter, float *leave) {
    float a, b;

    if (along == 0.0f) {
        return from >= low && from <= high;
    }
    a = (low - from) / along;
    b = (high - from) / along;
    *enter = fmaxf(*enter, fminf(a, b));
    *leave = fminf(*leave, fmaxf(a, b));
    return *enter <= *leave;
}

float arrow_path_meets_cylinder(const float from[3], const float to[3], const float base[3], float radius,
                                float height) {
    float dx = to[0] - from[0], dz = to[2] - from[2];
    float x = from[0] - base[0], z = from[2] - base[2];
    float enter = 0.0f, leave = 1.0f;
    float a = dx * dx + dz * dz;
    float b = x * dx + z * dz;
    float c = x * x + z * z - radius * radius;

    if (!clip(from[1], to[1] - from[1], base[1] - height, base[1], &enter, &leave)) {
        return -1.0f;
    }
    if (a == 0.0f) { /* straight up or down */
        return c <= 0.0f ? enter : -1.0f;
    }
    if (b * b - a * c < 0.0f) {
        return -1.0f;
    }
    enter = fmaxf(enter, (-b - sqrtf(b * b - a * c)) / a);
    leave = fminf(leave, (-b + sqrtf(b * b - a * c)) / a);
    return enter <= leave ? enter : -1.0f;
}

int arrow_path_on_screen(const float world_screen[16], const float point[3], float *x, float *y) {
    const float *m = world_screen;
    float w = m[3] * point[0] + m[7] * point[1] + m[11] * point[2] + m[15];

    if (!(w > 0.0f)) {
        return 0;
    }
    *x = (m[0] * point[0] + m[4] * point[1] + m[8] * point[2] + m[12]) / w;
    *y = (m[1] * point[0] + m[5] * point[1] + m[9] * point[2] + m[13]) / w;
    return 1;
}
