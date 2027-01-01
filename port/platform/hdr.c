/* HDR's maths (port/include/port/hdr.h). Mirrored by port/platform/shaders/hdr_encode.frag. */
#include "port/hdr.h"

#include <math.h>

float port_gamma(int choice, int automatic) {
    if (choice != PORT_GAMMA_MONITOR && choice != PORT_GAMMA_CRT) {
        choice = automatic;
    }
    return choice == PORT_GAMMA_CRT ? 2.4f : 2.2f;
}

float port_hdr_light(float channel, float gamma) {
    return channel <= 0 ? 0 : powf(channel, gamma);
}

float port_hdr_roll_off(float nits, float white_nits, float peak_nits) {
    if (peak_nits <= white_nits) {
        return nits < peak_nits ? nits : peak_nits; /* (no room above white) */
    }
    /* (begins at white: everything the PS2 could show is exact) */
    if (nits <= white_nits) {
        return nits;
    }
    float room = peak_nits - white_nits, over = nits - white_nits;
    return white_nits + room * over / (over + room); /* (slope 1 at white, the peak its limit) */
}

static const float m1 = 2610.0f / 16384.0f, m2 = 2523.0f / 4096.0f * 128.0f;
static const float c1 = 3424.0f / 4096.0f, c2 = 2413.0f / 4096.0f * 32.0f, c3 = 2392.0f / 4096.0f * 32.0f;

float port_hdr_pq(float nits) {
    float y = nits <= 0 ? 0 : nits >= 10000 ? 1 : nits / 10000;
    float p = powf(y, m1);
    return powf((c1 + c2 * p) / (1 + c3 * p), m2);
}

float port_hdr_from_pq(float signal) {
    float p = powf(signal <= 0 ? 0 : signal >= 1 ? 1 : signal, 1 / m2);
    float top = p - c1;
    return 10000 * powf((top > 0 ? top : 0) / (c2 - c3 * p), 1 / m1);
}
