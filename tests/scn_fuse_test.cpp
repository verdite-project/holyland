// The rules by which a see-through skin and its shine are one draw (port/gs/scene/scn_fuse.h), against the GS's alpha
// test and blend worked out alpha by alpha
#include "scn_fuse.h"

#include <cstdio>

namespace {

int failed = 0;

void check(bool ok, const char *what, unsigned a, unsigned b, unsigned c) {
    if (!ok && failed++ < 10) {
        printf("FAIL: %s (%u, %u, %u)\n", what, a, b, c);
    }
}

bool gs_passes(uint32_t atst, uint32_t aref, uint32_t a) {
    const bool passes[8] = {false, true, a < aref, a <= aref, a == aref, a >= aref, a > aref, a != aref};
    return passes[atst];
}

constexpr uint64_t test_of(bool on, uint32_t atst, uint32_t aref, uint32_t afail) {
    return uint64_t(on) | uint64_t(atst) << 1 | uint64_t(aref) << 4 | uint64_t(afail) << 12;
}

void alpha_tests() {
    for (uint32_t atst = 0; atst < 8; atst++) {
        for (uint32_t aref = 0; aref < 256; aref++) {
            const uint64_t test = test_of(true, atst, aref, 0);
            // (all[a]: every alpha from a on passes)
            bool all[257];
            all[256] = true;
            for (int a = 255; a >= 0; a--) {
                all[a] = all[a + 1] && gs_passes(atst, aref, uint32_t(a));
            }
            check(!scn::fails_only_at_zero(test) || all[1], "fails at an alpha over 0", atst, aref, 0);
            check(!scn::fails_only_at_zero(test_of(true, atst, aref, 1)), "AFAIL not KEEP", atst, aref, 1);
            for (uint32_t lo = 0; lo < 256; lo++) {
                check(!scn::passes_from(test, lo) || all[lo], "fails from lo on", atst, aref, lo);
                check(scn::passes_from(test_of(false, atst, aref, 0), lo), "no test", atst, aref, lo);
            }
        }
    }
    // the creatures' (TEST 0x5000D: GREATER 0, KEEP)
    check(scn::fails_only_at_zero(0x5000D), "a creature's skin", 0, 0, 0);
    check(scn::passes_from(0x5000D, 64) && !scn::passes_from(0x5000D, 0), "a creature's shine", 0, 0, 0);
}

// (A - B) * C + D with Cs 0 is what is left of Cd: taken only where that is linear and none to all of it for every C
void blends() {
    for (uint32_t alpha = 0; alpha < 256; alpha++) {
        if (!scn::blends_over_skin(alpha)) {
            continue;
        }
        const uint32_t a = alpha & 3, b = (alpha >> 2) & 3, c = (alpha >> 4) & 3, d = alpha >> 6;
        check(c != 1, "C is the destination's alpha", alpha, 0, 0);
        for (int k = 0; k <= 128; k++) {
            const int left = ((a == 1) - (b == 1)) * k + (d == 1) * 128; // (128ths)
            const int own = ((a == 0) - (b == 0)) * k + (d == 0) * 128;
            check(left >= 0 && left <= 128, "more or less than all of Cd left", alpha, unsigned(k), 0);
            check(own >= 0, "Cs taken away", alpha, unsigned(k), 0);
        }
    }
    check(scn::blends_over_skin(0x09), "a creature's shine's blend", 9, 0, 0);
    check(!scn::blends_over_skin(0x19), "by the destination's alpha", 0x19, 0, 0);
}

} // namespace

int main() {
    alpha_tests();
    blends();
    printf(failed ? "%d failed\n" : "ok\n", failed);
    return failed != 0;
}
