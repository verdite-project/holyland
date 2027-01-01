/* The weapon hand's sounds by themselves: port/audio/hand_voices.h */
#include "hand_voices.h"

#include <string.h>

#include "adpcm.h"
#include "spu2.h"

#define FILTER_TAPS 128
#define QUIET_TICKS 4 /* (ticks after a key-on in which the envelope may not have begun) */
#define STEP_ONE 0x1000u
#define STEP_MAX 0x4000u

typedef struct {
    int playing;
    uint32_t block;      /* the sample's block being played, a byte address in sound memory */
    uint32_t loop_block; /* where its end goes back to */
    int flags;           /* ... and that block's (ADPCM_FLAG_) */
    int16_t samples[ADPCM_BLOCK_SAMPLES];
    adpcm_hist history;
    int at;              /* the next sample of the block */
    uint32_t fraction;   /* of the way from `before` to `after`, in STEP_ONE-ths */
    int16_t before, after;
    int envelope;        /* at the last tick */
    int ticks;
} HandVoice;

static HandVoice hand[SPU2_CORES][SPU2_VOICES];
static int sounding;                 /* voices playing */
static int32_t past[FILTER_TAPS];    /* the mix's last frames, which the filter still needs */
static int past_sounds;              /* ... and they are not silent */
static int next_sample;              /* frames from this tick's start to its first sample */

static void load_block(HandVoice *v) {
    v->flags = adpcm_decode_block(spu2_ram() + v->block, v->samples, &v->history);
    if (v->flags & ADPCM_FLAG_LOOP_START) {
        v->loop_block = v->block;
    }
    v->at = 0;
}

static void stop(HandVoice *v) {
    sounding -= v->playing;
    v->playing = 0;
}

/* The next sample; the sound's own end stops the voice */
static int16_t fetch(HandVoice *v) {
    if (v->at == ADPCM_BLOCK_SAMPLES) {
        if ((v->flags & ADPCM_FLAG_LOOP_END) && !(v->flags & ADPCM_FLAG_LOOP_REPEAT)) {
            stop(v);
            return 0;
        }
        v->block = (v->flags & ADPCM_FLAG_LOOP_END ? v->loop_block : v->block + ADPCM_BLOCK_BYTES) % SPU2_RAM_SIZE;
        load_block(v);
    }
    return v->samples[v->at++];
}

void hand_voices_key_on(int core, int voice, uint32_t address, int of_hand) {
    HandVoice *v = &hand[core][voice];

    stop(v);
    if (!of_hand) {
        return;
    }
    memset(v, 0, sizeof(*v));
    v->playing = 1;
    v->block = v->loop_block = address % SPU2_RAM_SIZE & ~(uint32_t)(ADPCM_BLOCK_BYTES - 1);
    load_block(v);
    sounding++;
}

/* One side's volume as the SPU2 has it now, its phase left out */
static int loudness(int core, int voice, unsigned reg) {
    const int level = (int16_t)spu2_read_reg(core, SPU2_R_VP(voice) + reg);

    return level < 0 ? -level : level;
}

/* Adds the voice's frames since the last tick */
static void mix(HandVoice *v, int core, int voice, int32_t out[HAND_TICK_FRAMES]) {
    const uint32_t pitch = spu2_read_reg(core, SPU2_R_VP(voice) + SPU2_VP_PITCH);
    const uint32_t step = pitch < STEP_MAX ? pitch : STEP_MAX;
    const int envelope = spu2_read_reg(core, SPU2_R_VP(voice) + SPU2_VP_ENVX);
    const int from = v->ticks == 0 ? envelope : v->envelope; /* (an attack is mostly at once: not smoothed away) */
    const int left = loudness(core, voice, SPU2_VP_VOLXL), right = loudness(core, voice, SPU2_VP_VOLXR);
    const int volume = left > right ? left : right;

    for (int i = 0; i < HAND_TICK_FRAMES && v->playing; i++) {
        const int level = from + (envelope - from) * i / HAND_TICK_FRAMES;
        int sample;

        for (v->fraction += step; v->fraction >= STEP_ONE && v->playing; v->fraction -= STEP_ONE) {
            v->before = v->after;
            v->after = fetch(v);
        }
        sample = v->before + (v->after - v->before) * (int)(v->fraction & (STEP_ONE - 1)) / (int)STEP_ONE;
        out[i] += (sample * level >> 15) * volume >> 15;
    }
    v->envelope = envelope;
    v->ticks++;
    if (envelope == 0 && v->ticks > QUIET_TICKS) {
        stop(v); /* (keyed off and faded, or its voice taken) */
    }
}

/* A low-pass at 1.65 kHz over 48 kHz (a Hamming-windowed sinc; the whole sum is 32768) */
static const int16_t filter[FILTER_TAPS / 2] = {
    12, 11, 9, 7, 4, 1, -3, -7,
    -12, -17, -22, -27, -32, -35, -37, -38,
    -35, -30, -23, -12, 2, 18, 37, 56,
    76, 94, 111, 124, 132, 133, 127, 113,
    90, 58, 18, -29, -81, -138, -195, -250,
    -300, -341, -370, -383, -377, -349, -298, -222,
    -120, 6, 156, 327, 515, 716, 925, 1138,
    1346, 1546, 1731, 1894, 2032, 2139, 2212, 2251,
};

static int16_t clamp16(int64_t value) {
    return (int16_t)(value < INT16_MIN ? INT16_MIN : value > INT16_MAX ? INT16_MAX : value);
}

/* To the speaker's rate; how many samples */
static int bring_down(const int32_t frames[FILTER_TAPS + HAND_TICK_FRAMES], int16_t out[HAND_TICK_SAMPLES]) {
    int count = 0;

    for (; next_sample < HAND_TICK_FRAMES; next_sample += HAND_SAMPLE_FRAMES) {
        const int32_t *window = frames + next_sample;
        int64_t sum = 0;

        for (int tap = 0; tap < FILTER_TAPS / 2; tap++) {
            sum += (int64_t)filter[tap] * (window[tap] + window[FILTER_TAPS - 1 - tap]);
        }
        out[count++] = clamp16(sum / 32768);
    }
    next_sample -= HAND_TICK_FRAMES;
    return count;
}

int hand_voices_tick(int16_t out[HAND_TICK_SAMPLES]) {
    int32_t frames[FILTER_TAPS + HAND_TICK_FRAMES] = {0};
    int count;

    if (sounding == 0 && !past_sounds) {
        return 0;
    }
    memcpy(frames, past, sizeof(past));
    past_sounds = sounding != 0;
    for (int core = 0; core < SPU2_CORES; core++) {
        for (int voice = 0; voice < SPU2_VOICES; voice++) {
            if (hand[core][voice].playing) {
                mix(&hand[core][voice], core, voice, frames + FILTER_TAPS);
            }
        }
    }
    count = bring_down(frames, out);
    memcpy(past, frames + HAND_TICK_FRAMES, sizeof(past));
    return count;
}

void hand_voices_forget(void) {
    memset(hand, 0, sizeof(hand));
    memset(past, 0, sizeof(past));
    sounding = past_sounds = next_sample = 0;
}
