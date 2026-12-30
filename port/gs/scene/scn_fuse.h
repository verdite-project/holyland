// When program 0x280's two passes, a skin and its sphere-mapped shine, can be one draw though the skin shows what is
// behind it (scn_build.cpp's not_fusable_over; pcr_prim.h's SCN_FUSE_OVER draws it): the questions about the GS's
// registers alone. Header only, no state. Unit test: scn_fuse.
#pragma once

#include <cstdint>

namespace scn {

// TEST's alpha test, AFAIL KEEP: whether it fails at no alpha but 0. A pixel it leaves out is then one a blend by As
// draws nothing of
constexpr bool fails_only_at_zero(uint64_t test) {
    const uint32_t atst = uint32_t(test >> 1) & 7, aref = uint32_t(test >> 4) & 0xFF, afail = uint32_t(test >> 12) & 3;
    const bool gequal = atst == 5 && aref <= 1, greater_or_not_equal = atst >= 6 && aref == 0;
    return afail == 0 && (gequal || greater_or_not_equal);
}

// Whether TEST's alpha test passes at every alpha from lo on
constexpr bool passes_from(uint64_t test, uint32_t lo) {
    const uint32_t atst = uint32_t(test >> 1) & 7, aref = uint32_t(test >> 4) & 0xFF;
    const bool none = !(test & 1) || atst == 1;
    return none || (atst == 5 && lo >= aref) || (atst >= 6 && lo > aref);
}

// Whether ALPHA's (A - B) * C + D is one the shader draws over a skin's (pcr_prim.h's shine_parts): C the shine's alpha
// or FIX, and linear in what is under it, of which it leaves none to all: Cd C + Cs (every creature's), Cs C +
// Cd (1 - C), Cs C + Cd
constexpr bool blends_over_skin(uint64_t alpha) {
    const uint32_t c = uint32_t(alpha >> 4) & 3, abd = uint32_t(alpha) & 0xCF;
    return c != 1 && (abd == 0x09 || abd == 0x44 || abd == 0x48);
}

} // namespace scn
