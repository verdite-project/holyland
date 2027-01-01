#include "pcr_hdr_pixels.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "port/hdr.h"

namespace pcr {

namespace {

constexpr float HELD_WHITE = 65535.0f / PORT_HDR_RANGE;

uint32_t rgb(uint32_t r, uint32_t g, uint32_t b) {
    return r | g << 8 | b << 16 | 0xFF000000u;
}

// KF4_HDR_LIGHT's false colour of a pixel whose brightest channel is times white
uint32_t light_colour(float times) {
    if (times <= 1.002f) { // (a rounding over is not light)
        const uint32_t grey = uint32_t(times * 90.0f);
        return rgb(grey, grey, grey);
    }
    return times < 1.25f  ? rgb(60, 90, 255)
           : times < 1.5f ? rgb(0, 220, 90)
           : times < 2.0f ? rgb(255, 230, 0)
           : times < 3.0f ? rgb(255, 40, 0)
                          : rgb(255, 255, 255);
}

void print_light(const uint16_t *pixels, size_t count) {
    size_t over[5] = {};
    const float steps[5] = {1.002f, 1.25f, 1.5f, 2.0f, 3.0f};
    float most = 0;
    for (size_t i = 0; i < count; i++) {
        const uint16_t *p = pixels + i * 4;
        const float times = float(std::max({p[0], p[1], p[2]})) / HELD_WHITE;
        most = std::max(most, times);
        for (int s = 0; s < 5; s++) {
            over[s] += times > steps[s] ? 1 : 0;
        }
    }
    const double percent = count ? 100.0 / double(count) : 0;
    std::fprintf(stderr, "[hdr] light: above white %.3f%% (1.25x %.3f%%, 1.5x %.3f%%, 2x %.3f%%, 3x %.3f%%), most %.2fx\n",
                 double(over[0]) * percent, double(over[1]) * percent, double(over[2]) * percent,
                 double(over[3]) * percent, double(over[4]) * percent, double(most));
}

} // namespace

uint32_t hdr_channel_cut(uint16_t held) {
    return uint32_t(std::min(float(held) / HELD_WHITE * 255.0f + 0.5f, 255.0f));
}

void hdr_pixels_cut(const uint16_t *pixels, size_t count, uint32_t *out) {
    static const int light = std::getenv("KF4_HDR_LIGHT") ? std::atoi(std::getenv("KF4_HDR_LIGHT")) : 0;
    if (light >= 1) {
        print_light(pixels, count);
    }
    for (size_t i = 0; i < count; i++) {
        const uint16_t *p = pixels + i * 4;
        out[i] = light >= 2 ? light_colour(float(std::max({p[0], p[1], p[2]})) / HELD_WHITE)
                            : rgb(hdr_channel_cut(p[0]), hdr_channel_cut(p[1]), hdr_channel_cut(p[2]));
    }
}

} // namespace pcr
