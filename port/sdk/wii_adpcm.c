/* Yamaha ADPCM for the Wii Remote's speaker: port/include/port/wii_adpcm.h */
#include "port/wii_adpcm.h"

#define STEP_MIN 127
#define STEP_MAX 24576

static int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

/* What the speaker makes of one nibble: a sign bit and three bits of size, in eighths of the step */
static int16_t expand(WiiAdpcm *state, unsigned int nibble) {
    static const int step_scale[8] = {230, 230, 230, 230, 307, 409, 512, 614}; /* in 256ths */
    const int size = (int)(nibble & 7);
    const int change = state->step * (size * 2 + 1) / 8;

    state->predicted = clamp(state->predicted + (nibble & 8 ? -change : change), INT16_MIN, INT16_MAX);
    state->step = clamp(state->step * step_scale[size] / 256, STEP_MIN, STEP_MAX);
    return (int16_t)state->predicted;
}

static unsigned int compress(WiiAdpcm *state, int16_t sample) {
    const int change = sample - state->predicted;
    const int size = clamp((change < 0 ? -change : change) * 4 / state->step, 0, 7);
    const unsigned int nibble = (unsigned int)size | (change < 0 ? 8u : 0u);

    expand(state, nibble);
    return nibble;
}

void wii_adpcm_encode(WiiAdpcm *state, const int16_t *samples, uint8_t *out, size_t bytes) {
    for (size_t i = 0; i < bytes; i++) {
        const unsigned int first = compress(state, samples[i * 2]);

        out[i] = (uint8_t)(first << 4 | compress(state, samples[i * 2 + 1]));
    }
}

void wii_adpcm_decode(WiiAdpcm *state, const uint8_t *in, int16_t *samples, size_t bytes) {
    for (size_t i = 0; i < bytes; i++) {
        samples[i * 2] = expand(state, in[i] >> 4);
        samples[i * 2 + 1] = expand(state, in[i] & 0xFu);
    }
}
