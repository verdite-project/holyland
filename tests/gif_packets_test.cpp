// The GS's packets sent together (port/gs/pc/gif_packets.h): taken as they were added, their sizes and paths kept,
// whether all at once or in two goes with the rest moved in between; full by their number or their bytes.
#include "gif_packets.h"

#include <cstdio>
#include <utility>

using pcr::GifPackets;

namespace {

int failures = 0;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

std::vector<uint8_t> bytes_of(uint8_t value, size_t count) {
    return std::vector<uint8_t>(count, value);
}

void taken_in_order() {
    GifPackets packets;
    CHECK(packets.empty() && packets.all_taken() && !packets.take());
    packets.add(1, bytes_of(7, 16), 16);
    packets.add(3, bytes_of(8, 48), 4096); // (a known block named: more of the game's bytes than its own)
    packets.add(2, {}, 0);
    CHECK(!packets.empty() && !packets.all_taken());
    CHECK(packets.bytes() == 64 && packets.bytes_left() == 64);

    auto first = packets.take();
    CHECK(first && first->path == 1 && first->bytes.size() == 16 && first->bytes[0] == 7 && first->game_bytes == 16);
    CHECK(packets.bytes_left() == 48 && !packets.all_taken());

    GifPackets rest = std::move(packets); // (put back in the queue)
    auto second = rest.take();
    CHECK(second && second->path == 3 && second->bytes.size() == 48 && second->bytes[47] == 8 && second->game_bytes == 4096);
    auto third = rest.take();
    CHECK(third && third->path == 2 && third->bytes.empty());
    CHECK(rest.all_taken() && rest.bytes_left() == 0 && !rest.take());
}

void full_by_number_or_bytes() {
    GifPackets small;
    int count = 0;
    while (!small.full()) {
        small.add(1, bytes_of(0, 16), 16);
        count++;
    }
    CHECK(count > 1 && count <= 64);
    GifPackets big;
    big.add(3, bytes_of(0, size_t(1) << 20), size_t(1) << 20);
    CHECK(big.full());
    CHECK(big.take()->bytes.size() == size_t(1) << 20);
}

} // namespace

int main() {
    taken_in_order();
    full_by_number_or_bytes();
    std::printf(failures ? "%d failures\n" : "gif packets: all as they should be\n", failures);
    return failures ? 1 : 0;
}
