/* game/hand_sounds.c: which notes are the weapon hand's, and a slot used again */
#include <stdio.h>

#include "common.h"
#include "sound/sound.h"
#include "port/hand_sounds.h"

SoundJob se_com_job = {0}, sw_bank_job = {3}, mg_bank_job = {4};
static int failed;

static void check(const char *what, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failed += !ok;
}

static int noted(uint32_t slot, int bank, int sound) {
    port_hand_sounds_note(slot, bank, sound);
    return port_hand_sounds_is(slot);
}

int main(void) {
    check("nothing before a note", !port_hand_sounds_is(2));
    check("the weapon's bank", noted(2, 3, 1) && noted(2, 3, 2));
    check("the spell's", noted(0x64, 4, 0));
    check("a hit", noted(10, 0, 0x32) && noted(10, 0, 0x34));
    check("a wall struck", noted(11, 0, 0x23));
    check("a footstep in the hit's slot is not", !noted(10, 0, 0x20));
    check("nor a menu's sound, nor another bank's", !noted(1, 0, 0) && !noted(12, 7, 0x32));
    check("another slot keeps its own", port_hand_sounds_is(11));
    check("no such slot", !noted(0x7E, 3, 1) && !port_hand_sounds_is(0xFF));
    return failed != 0;
}
