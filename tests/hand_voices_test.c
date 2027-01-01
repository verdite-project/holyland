/* port/audio/hand_voices.c beside the SPU2 (third_party/ico-audio): what the hand's voices give is what the SPU2 plays,
   its pitch, volume, envelope, loop and end */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "adpcm.h"
#include "hand_voices.h"
#include "spu2.h"

#define ONE_SHOT 0x5000u
#define LOOPED 0x9000u
#define BLOCKS 200
static int failed;

static void check(const char *what, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

/* A sine of one block's length (28 samples), loud: filter 0 */
static void make_sample(uint32_t address, int looped) {
    uint8_t *at = spu2_ram() + address;

    for (int b = 0; b < BLOCKS; b++, at += ADPCM_BLOCK_BYTES) {
        at[0] = 1;
        at[1] = (uint8_t)(b == BLOCKS - 1 ? (looped ? 3 : 1) : b == 0 && looped ? 4 : 0);
        for (int i = 0; i < ADPCM_BLOCK_SAMPLES; i += 2) {
            const int low = (int)lround(7 * sin(i * 2 * 3.14159265 / ADPCM_BLOCK_SAMPLES));
            const int high = (int)lround(7 * sin((i + 1) * 2 * 3.14159265 / ADPCM_BLOCK_SAMPLES));

            at[2 + i / 2] = (uint8_t)((low & 0xF) | (high & 0xF) << 4);
        }
    }
}

static void start(int voice, uint32_t address, int pitch, int volume) {
    spu2_write_reg(0, SPU2_R_VP(voice) + SPU2_VP_VOLL, (uint16_t)volume, 0);
    spu2_write_reg(0, SPU2_R_VP(voice) + SPU2_VP_VOLR, (uint16_t)(-volume & 0x7FFF), 0); /* (its phase turned) */
    spu2_write_reg(0, SPU2_R_VP(voice) + SPU2_VP_PITCH, (uint16_t)pitch, 0);
    spu2_write_reg(0, SPU2_R_VP(voice) + SPU2_VP_ADSR1, 0x000F, 0);
    spu2_write_reg(0, SPU2_R_VP(voice) + SPU2_VP_ADSR2, 0x0005, 0);
    spu2_write_reg(0, SPU2_R_VA(voice) + SPU2_VA_SSA, (uint16_t)(address / 2 >> 16), 0);
    spu2_write_reg(0, SPU2_R_VA(voice) + SPU2_VA_SSA + 2, (uint16_t)(address / 2), 0);
    spu2_write_reg(0, SPU2_R_KON, (uint16_t)(1u << voice), 0);
    hand_voices_key_on(0, voice, address, 1);
}

static struct {
    int ticks;     /* until silent */
    double power;  /* mean, of the first 20 ticks */
    int crossings; /* of zero, in those */
} heard;

static void listen(int most) {
    int16_t out[HAND_TICK_SAMPLES], mix[HAND_TICK_FRAMES * 2];
    int last = 0, count;

    memset(&heard, 0, sizeof(heard));
    for (; heard.ticks < most; heard.ticks++) {
        spu2_render(mix, HAND_TICK_FRAMES);
        count = hand_voices_tick(out);
        if (count == 0) {
            return;
        }
        for (int i = 0; i < count && heard.ticks < 20; i++) {
            heard.power += (double)out[i] * out[i] / (20.0 * HAND_TICK_FRAMES / HAND_SAMPLE_FRAMES);
            if (abs(out[i]) > 50) {
                heard.crossings += last != 0 && (out[i] > 0) != (last > 0);
                last = out[i];
            }
        }
    }
}

/* The SPU2's own mix over a while, with the hand's voices read beside it or not */
static uint32_t mix_sum(int beside) {
    int16_t out[HAND_TICK_SAMPLES], mix[HAND_TICK_FRAMES * 2];
    uint32_t sum = 0;

    spu2_reset();
    make_sample(LOOPED, 1);
    for (int core = 0; core < SPU2_CORES; core++) {
        spu2_write_reg(core, SPU2_R_MMIX, 0xFFFF, 0);
        spu2_write_reg(core, SPU2_R_MVOLL, 0x3FFF, 0);
        spu2_write_reg(core, SPU2_R_AVOLL, 0x7FFF, 0);
        spu2_write_reg(core, SPU2_R_ATTR, 0xC000, 0);
        spu2_write_reg(core, SPU2_R_VMIXL, 1, 0);
    }
    start(0, LOOPED, 0x1234, 0x3FFF);
    for (int tick = 0; tick < 200; tick++) {
        spu2_render(mix, HAND_TICK_FRAMES);
        if (beside) {
            hand_voices_tick(out);
        }
        for (int i = 0; i < HAND_TICK_FRAMES * 2; i++) {
            sum = sum * 31 + (uint16_t)mix[i];
        }
    }
    hand_voices_forget();
    return sum;
}

int main(void) {
    int16_t out[HAND_TICK_SAMPLES];
    double loud;
    int crossings;

    spu2_reset();
    make_sample(ONE_SHOT, 0);
    make_sample(LOOPED, 1);
    check("silent at first", !hand_voices_tick(out));
    hand_voices_key_on(0, 3, ONE_SHOT, 0);
    check("another's voice is not heard", !hand_voices_tick(out));

    /* 200 blocks of 28 samples at a quarter of 48 kHz: 22400 frames, 112 ticks */
    start(0, ONE_SHOT, 0x400, 0x3FFF);
    listen(1000);
    loud = heard.power;
    crossings = heard.crossings;
    printf("     %d ticks, rms %.0f, %d crossings\n", heard.ticks, sqrt(loud), crossings);
    check("heard to its end and no longer", heard.ticks >= 112 && heard.ticks <= 115);
    check("its level", sqrt(loud) > 4000);
    /* 48000 / 4 / 28 = 429 Hz over 83 ms: 71 crossings */
    check("its pitch", crossings >= 69 && crossings <= 73);

    start(0, ONE_SHOT, 0x200, 0x1FFF);
    listen(1000);
    check("half the volume", heard.power > loud * 0.2 && heard.power < loud * 0.32);
    check("half the pitch, twice as long", abs(heard.crossings * 2 - crossings) <= 4 && heard.ticks >= 224);

    start(0, LOOPED, 0x1000, 0x3FFF);
    listen(300);
    check("a loop goes on", heard.ticks == 300);
    spu2_write_reg(0, SPU2_R_KOFF, 1, 0);
    listen(300);
    check("until it is keyed off", heard.ticks < 20);

    start(0, LOOPED, 0x1000, 0x3FFF);
    listen(5);
    hand_voices_key_on(0, 0, ONE_SHOT, 0);
    listen(5);
    check("its voice taken by another sound", heard.ticks <= 3);

    start(0, LOOPED, 0x1000, 0x3FFF);
    hand_voices_forget();
    check("forgotten", !hand_voices_tick(out));
    check("the SPU2's own sound is the same with and without", mix_sum(0) == mix_sum(1) && mix_sum(0) != 0);
    return failed != 0;
}
