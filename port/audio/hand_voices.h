/* The weapon hand's sounds (port/include/port/hand_sounds.h) once more by themselves, for a Wii Remote's speaker
   (port/audio/hand_voices.c). The SPU2 gives only its whole mix, so each of the hand's voices is decoded a second time
   from sound memory and follows the SPU2's own registers, its pitch, volume and envelope: it is bent, cut and faded as the
   one on the main speakers is. Nothing of the SPU2's is written: the game's sound stays as it was.

   Called by the synthesizer, under the audio lock, on whichever thread runs its tick. */
#ifndef PORT_AUDIO_HAND_VOICES_H
#define PORT_AUDIO_HAND_VOICES_H

#include <stdint.h>

/* SPU2 frames between two ticks, how many make a sample at the speaker's rate (WII_SPEAKER_HZ), and the most samples a tick
   gives */
#define HAND_TICK_FRAMES 200
#define HAND_SAMPLE_FRAMES 12
#define HAND_TICK_SAMPLES (HAND_TICK_FRAMES / HAND_SAMPLE_FRAMES + 1)

/* A voice keyed on, with the hand's sound (`address`: its sample's first byte in sound memory) or another's */
void hand_voices_key_on(int core, int voice, uint32_t address, int of_hand);
/* The sound since the last tick into `out`: how many samples, 0 when the hand is silent */
int hand_voices_tick(int16_t out[HAND_TICK_SAMPLES]);
/* (a save state loaded) */
void hand_voices_forget(void);

#endif
