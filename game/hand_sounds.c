/* hand_sounds.c: PC-only. The weapon hand's sounds: port/include/port/hand_sounds.h. */
#include <stdatomic.h>

#include "common.h"
#include "sound/sound.h"
#include "port/hand_sounds.h"

#define ANY_SOUND (-1)
#define SLOTS 0x7E

extern SoundJob se_com_job;
extern SoundJob sw_bank_job;
extern SoundJob mg_bank_job;

static const struct {
    const SoundJob *bank;
    int sound;
} of_hand[] = {
    {&sw_bank_job, ANY_SOUND}, /* the weapon's: swung, put in the hand, bounced off */
    {&mg_bank_job, ANY_SOUND}, /* the equipped spell's */
    {&se_com_job, 0x32},       /* a hit: the weapon's strongest kind of damage is the first, ... */
    {&se_com_job, 0x33},       /* ... second ... */
    {&se_com_job, 0x34},       /* ... or third */
    {&se_com_job, 0x23},       /* something solid struck */
};

static _Atomic u8 slot_is_hands[SLOTS];

static int is_of_hand(int bank, int sound) {
    for (size_t i = 0; i < sizeof(of_hand) / sizeof(of_hand[0]); i++) {
        if (of_hand[i].bank->result == bank && (of_hand[i].sound == ANY_SOUND || of_hand[i].sound == sound)) {
            return 1;
        }
    }
    return 0;
}

void port_hand_sounds_note(uint32_t slot, int bank, int sound) {
    if (slot < SLOTS) {
        atomic_store(&slot_is_hands[slot], (u8)is_of_hand(bank, sound));
    }
}

int port_hand_sounds_is(uint32_t slot) {
    return slot < SLOTS && atomic_load(&slot_is_hands[slot]);
}
