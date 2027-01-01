/* What a Wii Remote's speaker is sent, and when (port/sdk/wii_speaker.c): samples go in as the game makes them, a few
   at a time and unevenly, and come out as packets at the speaker's own pace, with the commands that wake it before a
   sound and mute it after.

   Pure: no device, no lock, the time is given. port/sdk/wii_link.c sends. */
#ifndef PORT_WII_SPEAKER_H
#define PORT_WII_SPEAKER_H

#include "port/wii_adpcm.h"
#include "port/wii_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 100 packets a second. At 6000 Hz, which the Wii's games use, a DolphinBar holds the remote's own reports back for 50 ms six
   times a second (measured 2027-01-01), and the pointer stutters; up to 4000 they come as they do in silence. */
#define WII_SPEAKER_HZ 4000
#define WII_SPEAKER_QUEUE 480 /* 120 ms: more than that waiting, the oldest goes */

typedef enum { WII_SPEAKER_MUTED, WII_SPEAKER_WAKING, WII_SPEAKER_PLAYING } WiiSpeakerState;

typedef struct {
    int16_t queue[WII_SPEAKER_QUEUE]; /* a ring */
    size_t first, count;
    WiiSpeakerState state;
    WiiAdpcm adpcm;
    uint64_t from_ns; /* muted: when the first sample waiting came */
    uint64_t due_ns;  /* playing: when the next packet goes */
    uint64_t last_ns; /* ... and when the last with sound went */
} WiiSpeaker;

/* All zero is a muted speaker with nothing to play. */

void wii_speaker_put(WiiSpeaker *speaker, const int16_t *samples, size_t count, uint64_t now_ns);
/* Samples made ready for so small a speaker: the lows it can barely play, most of a sword's swing, are turned down to make
   room, and the rest made louder, a quiet sound most (up to six times), the loudest hardly: a spell is far
   quieter than a sword in the game. The loudness follows the sound, not each sample, so its shape is kept. */
typedef struct {
    int low_before, low_out; /* the lows' filter: the last sample in, and out */
    int peak;                /* of late, fading */
} WiiLoudness;
int16_t wii_speaker_louder(WiiLoudness *loudness, int16_t sample);
/* A command to send now, 0 when none is due; ask again after each */
int wii_speaker_next(WiiSpeaker *speaker, uint64_t now_ns, int motor, WiiCommand *out);
/* How long until one may be due, `most_ms` at most */
int wii_speaker_wait_ms(const WiiSpeaker *speaker, uint64_t now_ns, int most_ms);

#ifdef __cplusplus
}
#endif

#endif
