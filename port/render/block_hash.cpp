// The mesh cache's hash of a block's bytes (block_hash.hpp)
#include "block_hash.hpp"

#include <string.h>

namespace {

const uint64_t MULTIPLIER = 0xFF51AFD7ED558CCDull;
const size_t LANES = 4;
const size_t STEP = LANES * 8;

uint64_t load8(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, 8);
    return v;
}

// One step of a chain: the 8 bytes mixed in, multiplied and the high half folded down
uint64_t mix(uint64_t h, uint64_t v) {
    h = (h ^ v) * MULTIPLIER;
    return h ^ (h >> 32);
}

// Every bit of h moved into every other (MurmurHash3's finalizer): a step only moves bits up, so a lane's high bits
// are spread before the lanes are folded together
uint64_t spread(uint64_t h) {
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    return h ^ (h >> 33);
}

} // namespace

uint64_t rd_block_hash(const uint8_t *bytes, size_t size) {
    const uint8_t *p = bytes;
    size_t n = size;
    // (each chain started differently, so the same 8 bytes in two lanes do not cancel)
    uint64_t lane[LANES] = {0x9E3779B97F4A7C15ull ^ n, 0xC2B2AE3D27D4EB4Full, 0x165667B19E3779F9ull, 0x27D4EB2F165667C5ull};
    size_t i = 0;

    for (; i + STEP <= n; i += STEP) {
        lane[0] = mix(lane[0], load8(p + i));
        lane[1] = mix(lane[1], load8(p + i + 8));
        lane[2] = mix(lane[2], load8(p + i + 16));
        lane[3] = mix(lane[3], load8(p + i + 24));
    }
    uint64_t h = spread(lane[0]);
    for (size_t k = 1; k < LANES; k++) {
        h = spread(h ^ spread(lane[k]));
    }
    for (; i + 8 <= n; i += 8) {
        h = mix(h, load8(p + i));
    }
    for (; i < n; i++) {
        h = (h ^ p[i]) * 0x100000001B3ull;
    }
    return spread(h);
}
