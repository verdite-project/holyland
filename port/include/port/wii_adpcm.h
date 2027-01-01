/* The Wii Remote speaker's sound format (port/sdk/wii_adpcm.c): Yamaha's 4-bit ADPCM, two samples a byte, the first in
   the high bits. Each sample depends on all before it, so both ends start from WII_ADPCM_START together. No threads of
   its own. */
#ifndef PORT_WII_ADPCM_H
#define PORT_WII_ADPCM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int predicted; /* the last sample as the speaker has it */
    int step;
} WiiAdpcm;

#define WII_ADPCM_START ((WiiAdpcm){0, 127})

/* `bytes` bytes from twice as many samples */
void wii_adpcm_encode(WiiAdpcm *state, const int16_t *samples, uint8_t *out, size_t bytes);
/* ... and back, as the remote does it (the tests, KF4_WII_SPEAKER_DUMP) */
void wii_adpcm_decode(WiiAdpcm *state, const uint8_t *in, int16_t *samples, size_t bytes);

#ifdef __cplusplus
}
#endif

#endif
