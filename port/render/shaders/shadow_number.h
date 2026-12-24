// The numbers of the shadows' triangles in the scene renderer's first-draw image (port/gs/scene/shaders/scn_first_draw.frag
// writes them with a MIN blend, pcr_prim.h's SCN_FIRST_DRAW reads them back), as the value the image holds: smaller for a
// smaller number, exact in the image's format, and below 1.0, which is no triangle.
//
// An R32F image holds n / 2^24. Vulkan does not promise that R32F blends; it does promise it of R16F, whose numbers
// carry SHADOW_NUMBER_HALF: n counts up through the half floats from the most negative to the last below 1.0, leaving
// out those between -2^-14 and 2^-14 (a blend may flush them to zero), SHADOW_NUMBER_HALF_COUNT in all.
// Compiled as C++ too (tests/shadow_number_test.cpp).
#ifndef SHADOW_NUMBER_H
#define SHADOW_NUMBER_H

#ifdef __cplusplus
#define SHADOW_UINT unsigned int
#define SHADOW_FN inline
#else
#define SHADOW_UINT uint
#define SHADOW_FN
#endif

#define SHADOW_NUMBER_HALF 0x80000000u
#define SHADOW_NUMBER_HALF_NEGATIVE 0x7800u // (0xFBFF down to 0x8400)
#define SHADOW_NUMBER_HALF_COUNT 0xB000u    // (then 0x0400 up to 0x3BFF: 45,056)

// The half float (its bits) of number n, below SHADOW_NUMBER_HALF_COUNT
SHADOW_FN SHADOW_UINT shadow_number_half_bits(SHADOW_UINT n) {
    return n < SHADOW_NUMBER_HALF_NEGATIVE ? 0xFBFFu - n : 0x0400u + (n - SHADOW_NUMBER_HALF_NEGATIVE);
}

#ifndef __cplusplus
float shadow_number_value(uint number) {
    if ((number & SHADOW_NUMBER_HALF) != 0u) {
        return unpackHalf2x16(shadow_number_half_bits(number & ~SHADOW_NUMBER_HALF)).x;
    }
    return float(number) * (1.0 / 16777216.0);
}
#endif

#endif
