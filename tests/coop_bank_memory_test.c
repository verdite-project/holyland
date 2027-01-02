/* coop_bank_memory_test: where the friends' sound banks go (game/coop_bank_memory.h). */
#include "coop_bank_memory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))

/* None outside what the game leaves free (its last bank ends at 0x1B3010; the reverbs are above 0x1D0940 and 0x1F5220), none over
   another, none beginning or ending off the driver's 16 bytes */
static void check_apart(const CoopBank banks[COOP_BANKS]) {
    int i, other;

    for (i = 0; i < COOP_BANKS; i++) {
        const uint32_t at = banks[i].at, end = at + banks[i].size;

        if (banks[i].size == 0) {
            continue;
        }
        CHECK(at % 16 == 0 && ((at >= 0x1B3010 && end <= 0x1D0940) || (at >= 0x1E0000 && end <= 0x1F5220)));
        for (other = 0; other < i; other++) {
            CHECK(banks[other].size == 0 || banks[other].at >= end || banks[other].at + banks[other].size <= at);
        }
    }
}

static int place(CoopBank banks[COOP_BANKS], uint32_t size, uint32_t now) {
    int bank = CoopBankMemory_Place(banks, size, now);

    if (bank >= 0) {
        banks[bank].used_at = now;
        CHECK(banks[bank].size == size);
    }
    check_apart(banks);
    return bank;
}

static void usual_party(void) {
    CoopBank banks[COOP_BANKS] = {{0}};
    int i;

    for (i = 0; i < 3; i++) {
        CHECK(place(banks, 52688, 1000) == i); /* three weapons */
    }
    CHECK(place(banks, 20512, 1000) == 3); /* and a spell */
}

static void longest_unused_goes(void) {
    CoopBank banks[COOP_BANKS] = {{0}};
    int i;

    for (i = 0; i < COOP_BANKS; i++) {
        CHECK(place(banks, 16000, 1000 + (uint32_t)i) == i);
    }
    CHECK(place(banks, 16000, 1010) == -1); /* (all may be heard still) */
    CHECK(banks[0].size == 16000);
    banks[0].used_at = 2000;
    CHECK(place(banks, 16000, 2001) == 1);
    banks[0].size = 0;
    CHECK(place(banks, 102720, 0xFFFFFFFF - 5) >= 0); /* the longest there is, others made way */
}

static void never(void) {
    CoopBank banks[COOP_BANKS] = {{0}}, before[COOP_BANKS];

    CHECK(place(banks, 16000, 10) == 0);
    memcpy(before, banks, sizeof(before));
    CHECK(place(banks, 0, 9999) == -1 && place(banks, 0xFFFFFFF0, 9999) == -1 && place(banks, 0x20000, 9999) == -1);
    CHECK(memcmp(before, banks, sizeof(before)) == 0); /* (nothing emptied for what cannot be) */
}

static void any_order(void) {
    CoopBank banks[COOP_BANKS] = {{0}};
    uint32_t now = 0xFFFFF000, random = 1; /* (the count comes round) */
    int i;

    for (i = 0; i < 20000; i++) {
        random = random * 1103515245u + 12345u;
        now += (random >> 16) % 200;
        (void)place(banks, 16 * (1 + (random >> 8) % 6420), now);
    }
}

int main(void) {
    usual_party();
    longest_unused_goes();
    never();
    any_order();
    return 0;
}
