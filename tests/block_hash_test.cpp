// rd_block_hash (port/render/block_hash.cpp): the same bytes the same hash, and a change anywhere, or another length,
// a different one
#include "../port/render/block_hash.hpp"

#include <stdio.h>

#include <chrono>
#include <set>
#include <vector>

static int failures;

static uint64_t hash(const std::vector<uint8_t> &bytes) {
    return rd_block_hash(bytes.data(), bytes.size());
}

#define CHECK(cond, ...)                                                                                               \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                                       \
            fprintf(stderr, __VA_ARGS__);                                                                              \
            fprintf(stderr, "\n");                                                                                     \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static std::vector<uint8_t> pattern(size_t n) {
    std::vector<uint8_t> v(n);
    uint32_t x = 12345;
    for (uint8_t &b : v) {
        x = x * 1103515245u + 12345u;
        b = uint8_t(x >> 16);
    }
    return v;
}

// Every bit of every length up to 200 bytes flipped: each gives a hash of its own (no two the same, none the bytes')
static void test_every_bit() {
    for (size_t n = 1; n <= 200; n++) {
        std::vector<uint8_t> bytes = pattern(n);
        std::set<uint64_t> seen{hash(bytes)};
        for (size_t bit = 0; bit < n * 8; bit++) {
            bytes[bit / 8] ^= uint8_t(1u << (bit % 8));
            bool fresh = seen.insert(hash(bytes)).second;
            bytes[bit / 8] ^= uint8_t(1u << (bit % 8));
            CHECK(fresh, "length %zu: bit %zu flipped gave a hash already seen", n, bit);
        }
        CHECK(hash(bytes) == hash(pattern(n)), "length %zu: the same bytes hashed differently", n);
    }
}

// Zeros of each length up to 512: all different
static void test_lengths() {
    std::set<uint64_t> seen;
    for (size_t n = 0; n <= 512; n++) {
        std::vector<uint8_t> zeros(n, 0);
        CHECK(seen.insert(hash(zeros)).second, "%zu zero bytes hash as a shorter run of them", n);
    }
}

// Two 8-byte words swapped, between lanes and within one: a different hash (a vertex's place moved to another)
static void test_swaps() {
    std::vector<uint8_t> bytes = pattern(256);
    uint64_t h = hash(bytes);
    for (size_t a = 0; a < 32; a++) {
        for (size_t b = a + 1; b < 32; b++) {
            std::vector<uint8_t> swapped = bytes;
            for (size_t k = 0; k < 8; k++) {
                std::swap(swapped[a * 8 + k], swapped[b * 8 + k]);
            }
            CHECK(hash(swapped) != h, "words %zu and %zu swapped hash the same", a, b);
        }
    }
}

// (not a check) its speed over a frame's worth at map 00's Head Eaters
static void report_speed() {
    std::vector<uint8_t> bytes = pattern(6 << 20);
    uint64_t sum = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; i++) {
        bytes[i] ^= 1;
        sum += hash(bytes);
    }
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 20;
    printf("block_hash: 6 MB in %.3f ms (%.1f GB/s) [%llx]\n", s * 1e3, 6.0 * 1048576 / s / 1e9, (unsigned long long)(sum & 0xF));
}

int main() {
    test_every_bit();
    test_lengths();
    test_swaps();
    report_speed();
    if (failures) {
        fprintf(stderr, "%d failures\n", failures);
        return 1;
    }
    printf("block_hash: all passed\n");
    return 0;
}
