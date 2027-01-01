/* The weapon hand's sounds by themselves: port/audio/hand_voices.h */
#include "hand_voices.h"

#include <string.h>

#include "adpcm.h"
#include "spu2.h"

#define FILTER_TAPS 256
#define FILTER_TICKS ((FILTER_TAPS + HAND_TICK_FRAMES - 1) / HAND_TICK_FRAMES) /* until the last of a sound is through it */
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
static int past_sounds;              /* ... and for how many ticks they are not silent */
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

/* What is above 700 Hz made four times as loud (so small a speaker is dull, and the game's swings are mostly below), and
   nothing above 1.8 kHz: four low-passes at 1.8 kHz less three at 700 Hz over 48 kHz, each a Hamming-windowed sinc. In
   16384ths, so the whole is made half as loud, to leave room for it. */
static const int16_t filter[FILTER_TAPS / 2] = {
    -5, -5, -4, -3, 0, 3, 6, 10,
    13, 18, 21, 25, 28, 31, 32, 32,
    31, 29, 25, 20, 13, 6, -3, -11,
    -20, -29, -36, -43, -47, -50, -51, -49,
    -45, -39, -31, -23, -13, -4, 5, 12,
    16, 18, 16, 10, 0, -14, -31, -51,
    -72, -94, -115, -134, -149, -159, -162, -158,
    -146, -126, -97, -61, -19, 29, 80, 131,
    181, 227, 267, 298, 319, 329, 326, 310,
    283, 245, 198, 146, 91, 37, -14, -56,
    -88, -106, -108, -94, -63, -16, 45, 117,
    195, 276, 352, 418, 469, 499, 502, 474,
    413, 318, 188, 25, -165, -378, -607, -842,
    -1073, -1290, -1483, -1640, -1752, -1810, -1807, -1739,
    -1603, -1398, -1128, -799, -417, 6, 458, 925,
    1392, 1845, 2266, 2643, 2962, 3211, 3383, 3468,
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

    if (sounding == 0 && past_sounds == 0) {
        return 0;
    }
    memcpy(frames, past, sizeof(past));
    past_sounds = sounding != 0 ? FILTER_TICKS : past_sounds - 1;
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
