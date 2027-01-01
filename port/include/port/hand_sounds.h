/* Which of the game's sounds come from the player's weapon hand (game/hand_sounds.c): the weapon swung, put in the hand
   or bounced off, what it strikes, and the equipped spell's own sound. A Wii Remote's speaker plays these too
   (port/audio/hand_voices.h).

   A sound is known by its slot (0 to 125), the id its note carries to the synthesizer. Every note the game starts says
   anew whether its slot is the hand's, so one that is used again keeps nothing of the last sound. */
#ifndef PORT_HAND_SOUNDS_H
#define PORT_HAND_SOUNDS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* (the game's thread; SoundDriver_NoteOn) A note about to start: `bank` the driver's voice index of its bank, `sound`
   its program there */
void port_hand_sounds_note(uint32_t slot, int bank, int sound);
/* (any thread) Whether the slot's newest note is the hand's; 0 for an id that is no slot */
int port_hand_sounds_is(uint32_t slot);

#ifdef __cplusplus
}
#endif

#endif
