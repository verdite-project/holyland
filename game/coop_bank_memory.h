/* coop_bank_memory.h: PC-only. Where in the PS2's sound memory the friends' sound banks go (coop_banks.h): in what the game leaves
   free, the ones longest unused making room. No game in it: tests/coop_bank_memory_test.c. */
#ifndef COOP_BANK_MEMORY_H
#define COOP_BANK_MEMORY_H

#include <stdint.h>

#define COOP_BANKS 5              /* the driver's voices 11 to 15, which the game never uses */
#define COOP_BANK_HELD_VBLANKS 120 /* one used so lately may be heard still, and stays */

typedef struct {
    int kind, number;    /* whose sounds */
    uint32_t at, size;   /* in sound memory; size 0: nothing in it */
    uint32_t used_at;    /* vblanks */
} CoopBank;

/* Finds room for `size` bytes (a multiple of 64), emptying the banks it has to. The bank to load, with its `at` and `size` set; -1,
   and nothing emptied: there is no room now. */
int CoopBankMemory_Place(CoopBank banks[COOP_BANKS], uint32_t size, uint32_t now);

#endif
