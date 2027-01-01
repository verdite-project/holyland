/* The pace of a Wii Remote's speaker: port/include/port/wii_speaker.h */
#include "port/wii_speaker.h"

#define MS 1000000ull
#define PACKET_SAMPLES ((size_t)WII_SPEAKER_BYTES * 2)
#define PACKET_NS (1000000000ull * PACKET_SAMPLES / WII_SPEAKER_HZ)

#define GATHER_NS (20 * MS)     /* before a sound: the sound device asks for about this much at a time */
#define BEHIND_NS (2 * PACKET_NS) /* later than this, the time lost is let go, not caught up in a burst */
#define MUTE_NS (500 * MS)      /* quiet for so long: muted (its hiss, its battery) */

#define LOUDER 6
#define LOWS_KEPT 629 /* in 1024ths: 1 / (1 + 2 pi 400 / WII_SPEAKER_HZ) */
#define PEAK_FADE 400 /* samples: a tenth of a second */

void wii_speaker_put(WiiSpeaker *s, const int16_t *samples, size_t count, uint64_t now_ns) {
    if (s->count == 0) {
        s->from_ns = now_ns;
    }
    for (size_t i = 0; i < count; i++) {
        if (s->count == WII_SPEAKER_QUEUE) {
            s->first = (s->first + 1) % WII_SPEAKER_QUEUE;
            s->count--;
        }
        s->queue[(s->first + s->count++) % WII_SPEAKER_QUEUE] = samples[i];
    }
}

/* Down 6 dB an octave below 400 Hz */
static int without_lows(WiiLoudness *loudness, int sample) {
    loudness->low_out = (loudness->low_out + sample - loudness->low_before) * LOWS_KEPT / 1024;
    loudness->low_before = sample;
    return loudness->low_out;
}

int16_t wii_speaker_louder(WiiLoudness *loudness, int16_t sample) {
    const int kept = without_lows(loudness, sample);
    const int size = kept < 0 ? -kept : kept;
    const int faded = loudness->peak - (loudness->peak + PEAK_FADE - 1) / PEAK_FADE;

    loudness->peak = size > faded ? size : faded;
    return (int16_t)((int64_t)kept * LOUDER * INT16_MAX / (INT16_MAX + (LOUDER - 1) * (int64_t)loudness->peak + LOUDER));
}

/* The next packet's; a sound's last is filled up with silence */
static WiiCommand packet(WiiSpeaker *s, int motor) {
    int16_t samples[PACKET_SAMPLES] = {0};
    uint8_t bytes[WII_SPEAKER_BYTES];

    for (size_t i = 0; i < PACKET_SAMPLES && s->count > 0; i++) {
        samples[i] = s->queue[s->first];
        s->first = (s->first + 1) % WII_SPEAKER_QUEUE;
        s->count--;
    }
    wii_adpcm_encode(&s->adpcm, samples, bytes, sizeof(bytes));
    return wii_command_sound(bytes, sizeof(bytes), motor);
}

static int next_while_playing(WiiSpeaker *s, uint64_t now_ns, int motor, WiiCommand *out) {
    if (s->count == 0) {
        if (now_ns < s->last_ns + MUTE_NS) {
            return 0;
        }
        s->state = WII_SPEAKER_MUTED;
        *out = wii_command_speaker_mute(1, motor);
        return 1;
    }
    if (now_ns < s->due_ns) {
        return 0;
    }
    s->due_ns = (now_ns > s->due_ns + BEHIND_NS ? now_ns : s->due_ns) + PACKET_NS;
    s->last_ns = now_ns;
    *out = packet(s, motor);
    return 1;
}

int wii_speaker_next(WiiSpeaker *s, uint64_t now_ns, int motor, WiiCommand *out) {
    switch (s->state) {
    case WII_SPEAKER_MUTED:
        if (s->count == 0 || now_ns < s->from_ns + GATHER_NS) {
            return 0;
        }
        s->state = WII_SPEAKER_WAKING;
        *out = wii_command_speaker_restart(motor);
        return 1;
    case WII_SPEAKER_WAKING:
        s->state = WII_SPEAKER_PLAYING;
        s->adpcm = WII_ADPCM_START;
        s->due_ns = s->last_ns = now_ns;
        *out = wii_command_speaker_mute(0, motor);
        return 1;
    case WII_SPEAKER_PLAYING:
        return next_while_playing(s, now_ns, motor, out);
    }
    return 0;
}

int wii_speaker_wait_ms(const WiiSpeaker *s, uint64_t now_ns, int most_ms) {
    uint64_t due_ns;
    int ms;

    if (s->state == WII_SPEAKER_WAKING) {
        return 0;
    }
    if (s->count == 0) {
        return most_ms; /* (a sound that starts meanwhile is gathered for as long anyway) */
    }
    due_ns = s->state == WII_SPEAKER_MUTED ? s->from_ns + GATHER_NS : s->due_ns;
    ms = due_ns <= now_ns ? 0 : (int)((due_ns - now_ns + MS - 1) / MS);
    return ms < most_ms ? ms : most_ms;
}
