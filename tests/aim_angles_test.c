/* game/aim_angles.c: the way a place in the picture looks along leads back to that place, however the camera looks */
#include <math.h>
#include <stdio.h>

#include "aim_angles.h"

static int failed;

static void check(const char *what, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

static int near(float a, float b) {
    return fabsf(a - b) < 1e-4f;
}

/* Where a far point along `way` is in the picture: the game's own view (GameLoop_SetCamera: turned back by the heading,
   then by the pitch) of its own direction (EffectAngle_ToVector: ahead, leaned by the pitch, then turned) */
static void seen_at(AimAngles way, AimAngles camera, ViewSpan span, float *x, float *y) {
    const float east = cosf(way.pitch) * sinf(way.heading), down = -sinf(way.pitch),
                north = cosf(way.pitch) * cosf(way.heading);
    const float right = east * cosf(camera.heading) - north * sinf(camera.heading);
    const float level = east * sinf(camera.heading) + north * cosf(camera.heading);
    const float lower = down * cosf(camera.pitch) + level * sinf(camera.pitch);
    const float ahead = level * cosf(camera.pitch) - down * sinf(camera.pitch);

    *x = (right / ahead / span.half_width + 1) / 2;
    *y = (lower / ahead / span.half_height + 1) / 2;
}

int main(void) {
    const ViewSpan span = {320.0f / 512, 224.0f / 512};
    const AimAngles level = {0, 0};
    AimAngles a = aim_angles(0.5f, 0.5f, (AimAngles){0.3f, -2.0f}, span);
    int all_back = 1;

    check("the middle is the camera's own way", near(a.pitch, 0.3f) && near(a.heading, -2.0f));
    a = aim_angles(1, 0.5f, level, span);
    check("the right edge is to the right", near(a.heading, atanf(320.0f / 512)) && near(a.pitch, 0));
    a = aim_angles(0.5f, 0, level, span);
    check("the top is up", near(a.pitch, atanf(224.0f / 512)) && near(a.heading, 0));
    for (float pitch = -1.0f; pitch <= 1.0f; pitch += 0.25f) {
        for (float heading = -3.0f; heading <= 3.0f; heading += 0.5f) {
            for (float x = 0; x <= 1; x += 0.25f) {
                for (float y = 0; y <= 1; y += 0.25f) {
                    const AimAngles camera = {pitch, heading};
                    float back_x, back_y;

                    seen_at(aim_angles(x, y, camera, span), camera, span, &back_x, &back_y);
                    all_back = all_back && near(back_x, x) && near(back_y, y);
                }
            }
        }
    }
    check("every place leads back to itself", all_back);
    return failed != 0;
}
