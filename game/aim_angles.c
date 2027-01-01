/* aim_angles.c: PC-only. See aim_angles.h. */
#include <math.h>

#include "aim_angles.h"

AimAngles aim_angles(float x, float y, AimAngles camera, ViewSpan span) {
    /* in the camera's own space: right, down, ahead */
    const float right = (x * 2.0f - 1.0f) * span.half_width, down = (y * 2.0f - 1.0f) * span.half_height;
    /* leaned by the camera's pitch about its right, then turned by its heading about the upright */
    const float pitch_sine = sinf(camera.pitch), pitch_cosine = cosf(camera.pitch);
    const float level_down = down * pitch_cosine - pitch_sine, level_ahead = down * pitch_sine + pitch_cosine;
    const float sine = sinf(camera.heading), cosine = cosf(camera.heading);
    const float east = right * cosine + level_ahead * sine, north = level_ahead * cosine - right * sine;

    return (AimAngles){atan2f(-level_down, sqrtf(east * east + north * north)), atan2f(east, north)};
}
