/* port/sdk/wii_speaker.c and wii_adpcm.c: a sound there and back, the packets' pace, waking and muting */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/wii_speaker.h"

#define MS 1000000ull
static int failed;

static void check(const char *what, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

static int16_t tone(int i) {
    return (int16_t)(12000 * sin(i * 2 * 3.14159265 * 440 / WII_SPEAKER_HZ));
}

static void there_and_back(void) {
    WiiAdpcm out = WII_ADPCM_START, in = WII_ADPCM_START;
    int16_t samples[1200], back[1200];
    uint8_t bytes[600];
    double wanted = 0, wrong = 0;

    for (int i = 0; i < 1200; i++) {
        samples[i] = tone(i);
    }
    wii_adpcm_encode(&out, samples, bytes, 600);
    wii_adpcm_decode(&in, bytes, back, 600);
    for (int i = 100; i < 1200; i++) {
        wanted += (double)samples[i] * samples[i];
        wrong += (double)(samples[i] - back[i]) * (samples[i] - back[i]);
    }
    check("a tone comes back, 20 dB over the noise", wanted > 100 * wrong);
    check("both ends agree", out.predicted == in.predicted && out.step == in.step);
    for (int i = 0; i < 1200; i++) {
        samples[i] = i / 8 % 2 ? INT16_MAX : INT16_MIN;
    }
    wii_adpcm_encode(&out, samples, bytes, 600);
    check("the loudest square wave keeps in range", out.step <= 24576 && out.step >= 127);
}

/* Sounds given `each` samples at a time every `every_ms`; what was sent by the end */
static struct {
    int packets, others, longest_gap_ms, most_at_once;
} sent;

static void run(WiiSpeaker *s, int each, int every_ms, int from_ms, int sound_ms, int until_ms) {
    int last = -1;

    memset(&sent, 0, sizeof(sent));
    for (int ms = from_ms, n = 0; ms < until_ms; ms++) {
        int16_t samples[256];
        WiiCommand c;
        int now = 0;

        if (ms < from_ms + sound_ms && (ms - from_ms) % every_ms == 0) {
            for (int i = 0; i < each; i++) {
                samples[i] = tone(n++);
            }
            wii_speaker_put(s, samples, (size_t)each, (uint64_t)ms * MS);
        }
        while (wii_speaker_next(s, (uint64_t)ms * MS, 0, &c)) {
            if (c.bytes[0] != 0x18) {
                sent.others++;
                continue;
            }
            if (last >= 0 && ms - last > sent.longest_gap_ms) {
                sent.longest_gap_ms = ms - last;
            }
            last = ms;
            sent.packets++;
            now++;
        }
        sent.most_at_once = now > sent.most_at_once ? now : sent.most_at_once;
    }
}

static void pace(void) {
    WiiSpeaker s = {0};
    WiiCommand c;

    check("silent: nothing to send, a long wait", !wii_speaker_next(&s, 0, 0, &c) && wii_speaker_wait_ms(&s, 0, 20) == 20);
    run(&s, 84, 21, 1000, 420, 1600); /* (as a sound device of 1024 frames asks) */
    check("420 ms is 42 packets", sent.packets == 42);
    check("woken by two commands, not muted yet", sent.others == 2 && s.state == WII_SPEAKER_PLAYING);
    check("no gap though it comes in lumps", sent.longest_gap_ms <= 11);
    check("one at a time", sent.most_at_once == 1);
    run(&s, 17, 4, 1700, 40, 1900);
    check("a sound soon after needs no waking", sent.others == 0 && sent.packets == 5);
    run(&s, 1, 1, 1900, 0, 2600);
    check("muted after half a second", sent.others == 1 && s.state == WII_SPEAKER_MUTED);
}

static void held_up(void) {
    WiiSpeaker s = {0};
    WiiCommand c;
    int16_t samples[200] = {0};
    int n = 0;

    for (int i = 0; i < 10; i++) {
        samples[0] = (int16_t)i;
        wii_speaker_put(&s, samples, 200, 0);
    }
    check("the oldest goes when too much waits", s.count == WII_SPEAKER_QUEUE && s.queue[(s.first + 80) % WII_SPEAKER_QUEUE] == 8);
    while (wii_speaker_next(&s, 20 * MS, 0, &c)) {
    }
    while (wii_speaker_next(&s, 200 * MS, 0, &c)) {
        n++;
    }
    check("held up for long: no burst after", n == 1);
    check("the next a packet's time on", wii_speaker_wait_ms(&s, 200 * MS, 20) == 10);
}

static int loudest_of(int level, double hz) {
    WiiLoudness loudness = {0};
    int most = 0;

    for (int i = 0; i < 2000; i++) {
        const int out = wii_speaker_louder(&loudness, (int16_t)(level * sin(i * 2 * 3.14159265 * hz / WII_SPEAKER_HZ)));

        most = abs(out) > most ? abs(out) : most;
    }
    return most;
}

static void louder(void) {
    WiiLoudness loudness = {0};
    int most = 0;

    check("a quiet sound made much louder", loudest_of(100, 1000) >= 400);
    check("a louder one is louder still", loudest_of(3000, 1000) < loudest_of(15000, 1000) &&
                                              loudest_of(15000, 1000) < loudest_of(32767, 1000));
    check("the lows turned down", loudest_of(1000, 80) * 3 < loudest_of(1000, 1000));
    for (int i = 0; i < 2000; i++) {
        const int out = wii_speaker_louder(&loudness, i / 2 % 2 ? INT16_MAX : INT16_MIN);

        most = abs(out) > most ? abs(out) : most;
    }
    check("the loudest there is keeps in range", most > 25000 && most <= 32767);
    for (int i = 0; i < 8000; i++) {
        wii_speaker_louder(&loudness, 0);
    }
    check("a loud sound's hold lets go", loudness.peak == 0);
}

int main(void) {
    louder();
    there_and_back();
    pace();
    held_up();
    return failed != 0;
}
