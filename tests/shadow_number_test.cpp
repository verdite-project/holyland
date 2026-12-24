// Checks port/render/shaders/shadow_number.h's half floats, compiled here from the same source as the shaders: over
// every number an R16F first-draw image can hold, each value is larger than the one before (the MIN blend keeps the
// first triangle), is a normal half float (no blend flushes it to zero) and is below 1.0 (the cleared image).
//
//     out/<preset>/shadow_number_test     prints the failures, and exits 1 if any
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "../port/render/shaders/shadow_number.h"

// The value of a normal half float's bits
static double half_value(uint32_t bits) {
    const int exponent = int(bits >> 10 & 0x1F);
    const double size = std::ldexp(1.0 + double(bits & 0x3FF) / 1024.0, exponent - 15);
    return bits & 0x8000 ? -size : size;
}

int main() {
    int failures = 0;
    double before = -INFINITY;
    for (uint32_t n = 0; n < SHADOW_NUMBER_HALF_COUNT; n++) {
        const uint32_t bits = shadow_number_half_bits(n), exponent = bits >> 10 & 0x1F;
        const double value = half_value(bits);
        if (bits > 0xFFFF || exponent == 0 || exponent == 31 || !(value > before) || !(value < 1.0)) {
            printf("number %u: half 0x%04X (%g) after %g\n", n, bits, value, before);
            failures++;
        }
        before = value;
    }
    // (the count is the most there is room for: the next would be the cleared image's)
    if (half_value(shadow_number_half_bits(SHADOW_NUMBER_HALF_COUNT)) != 1.0) {
        printf("the number after the last is not 1.0\n");
        failures++;
    }
    printf("shadow_number: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
