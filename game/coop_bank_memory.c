/* PC-only: see coop_bank_memory.h. */
#include "coop_bank_memory.h"

#include <string.h>

/* Free of the game's own: from the end of its last bank (mg, 0x1AA410 + 0x8C00) up to where the music's reverb works at its longest
   (the Space Echo of rev_para.dat, 0xF6C0 bytes below 0x1E0000), and from there up to the maps' (a Hall, 0xADE0 below 0x200000) */
static const struct {
    uint32_t first, end;
} areas[] = {{0x1B3010, 0x1D0900}, {0x1E0000, 0x1F5200}};

/* The first place at or after `at` past every bank that lies across [at, at + size) */
static uint32_t past_banks(const CoopBank banks[COOP_BANKS], uint32_t at, uint32_t size) {
    int i;

    for (i = 0; i < COOP_BANKS; i++) {
        if (banks[i].size != 0 && at < banks[i].at + banks[i].size && banks[i].at < at + size) {
            at = banks[i].at + banks[i].size;
            i = -1; /* (the others again, from there) */
        }
    }
    return at;
}

/* 0: no gap is so long */
static uint32_t gap_for(const CoopBank banks[COOP_BANKS], uint32_t size) {
    unsigned i;

    for (i = 0; i < sizeof(areas) / sizeof(areas[0]); i++) {
        uint32_t at = past_banks(banks, areas[i].first, size);

        if (at <= areas[i].end && size <= areas[i].end - at) {
            return at;
        }
    }
    return 0;
}

static int empty_bank(const CoopBank banks[COOP_BANKS]) {
    int i;

    for (i = 0; i < COOP_BANKS; i++) {
        if (banks[i].size == 0) {
            return i;
        }
    }
    return -1;
}

static int longest_unused(const CoopBank banks[COOP_BANKS], uint32_t now) {
    uint32_t longest = COOP_BANK_HELD_VBLANKS - 1;
    int i, found = -1;

    for (i = 0; i < COOP_BANKS; i++) {
        if (banks[i].size != 0 && now - banks[i].used_at > longest) {
            longest = now - banks[i].used_at;
            found = i;
        }
    }
    return found;
}

int CoopBankMemory_Place(CoopBank banks[COOP_BANKS], uint32_t size, uint32_t now) {
    CoopBank left[COOP_BANKS];

    if (size == 0 || size > 0x200000) {
        return -1;
    }
    memcpy(left, banks, sizeof(left));
    for (;;) {
        int bank = empty_bank(left), unused;
        uint32_t at = gap_for(left, size);

        if (bank >= 0 && at != 0) {
            left[bank].at = at;
            left[bank].size = size;
            memcpy(banks, left, sizeof(left));
            return bank;
        }
        unused = longest_unused(left, now);
        if (unused < 0) {
            return -1;
        }
        left[unused].size = 0;
    }
}
