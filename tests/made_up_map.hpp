// A small made-up map for the map file's tests: three rooms, four objects, two enemies and two items, with every part
// the game's maps have (no game data). Each part after the lists starts with its own mark, to see it is moved whole.
#pragma once

#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

namespace made_up {

inline void put16(std::vector<std::uint8_t> &b, std::size_t at, unsigned v) {
    b[at] = static_cast<std::uint8_t>(v);
    b[at + 1] = static_cast<std::uint8_t>(v >> 8);
}
inline void put32(std::vector<std::uint8_t> &b, std::size_t at, std::uint32_t v) {
    put16(b, at, v & 0xFFFF);
    put16(b, at + 2, v >> 16);
}
inline void put_float(std::vector<std::uint8_t> &b, std::size_t at, float v) {
    std::uint32_t word;
    std::memcpy(&word, &v, 4);
    put32(b, at, word);
}
inline std::uint32_t get32(std::span<const std::uint8_t> b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at] | b[at + 1] << 8 | b[at + 2] << 16) | static_cast<std::uint32_t>(b[at + 3]) << 24;
}

inline constexpr int kRooms = 3, kFlagBlocks = 2, kObjects = 4, kEnemies = 2, kItems = 2;
inline constexpr std::size_t kObjectsAt = 0x17C0 + kRooms * 0x80 + kFlagBlocks * 0x40 + 0x200;
inline constexpr std::size_t kEnemiesAt = kObjectsAt + kObjects * 0x80;
inline constexpr std::size_t kItemsAt = kEnemiesAt + kEnemies * 0x60;
inline constexpr std::size_t kPartsAt = kItemsAt + kItems * 0x40 + 0x50;
inline constexpr std::size_t kPartSize = 0x40;
// where the header keeps each part's offset, in the order the parts lie in the file
inline constexpr std::size_t kOffsetsAt[] = {0x04, 0x08, 0x0C, 0x14, 0x18, 0x20, 0x4C, 0x24, 0x28};
inline constexpr std::size_t kPartCount = std::size(kOffsetsAt);

inline std::vector<std::uint8_t> map() {
    std::vector<std::uint8_t> b(kPartsAt + kPartCount * kPartSize);
    for (std::size_t i = 0x17C0; i < b.size(); i++) {
        b[i] = static_cast<std::uint8_t>(i * 7); // every byte is kept, known or not
    }
    put32(b, 0x00, static_cast<std::uint32_t>(b.size()));
    for (std::size_t i = 0; i < kPartCount; i++) { // (0x10, the jointed models, stays 0: not there)
        put32(b, kOffsetsAt[i], static_cast<std::uint32_t>(kPartsAt + i * kPartSize));
        put32(b, kPartsAt + i * kPartSize, 0xABCD0000u + static_cast<std::uint32_t>(i));
    }
    const std::size_t sound = kPartsAt + (kPartCount - 1) * kPartSize;
    put32(b, sound + 0x04, static_cast<std::uint32_t>(sound + 0x20)); // from the start of the file
    put32(b, sound + 0x08, 0x10);                                     // from the bank: not moved
    put32(b, sound + 0x0C, static_cast<std::uint32_t>(sound + 0x30));
    put16(b, 0x3C, kRooms);
    put16(b, 0x3E, kFlagBlocks);
    put16(b, 0x40, kObjects);
    put16(b, 0x42, kEnemies);
    put16(b, 0x44, kItems);
    for (int i = 0; i < kObjects; i++) {
        const std::size_t at = kObjectsAt + static_cast<std::size_t>(i) * 0x80;
        for (std::size_t k = 0; k < 12; k++) {
            put_float(b, at + k * 4, static_cast<float>(i * 100) + static_cast<float>(k));
        }
        std::memset(&b[at + 0x38], 0, 8);
        b[at + 0x3A] = static_cast<std::uint8_t>(i); // its id
    }
    for (int i = 0; i < kEnemies; i++) {
        std::memset(&b[kEnemiesAt + static_cast<std::size_t>(i) * 0x60 + 0x38], 0, 8);
    }
    return b;
}

} // namespace made_up
