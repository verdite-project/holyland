// Numbers in the game's files: little-endian, at any alignment. The caller has checked they are in range.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace port::map {

using Bytes = std::span<const std::uint8_t>;

inline std::uint16_t get16(Bytes b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); }
inline std::uint32_t get32(Bytes b, std::size_t at) {
    return get16(b, at) | static_cast<std::uint32_t>(get16(b, at + 2)) << 16;
}
inline std::uint64_t get64(Bytes b, std::size_t at) {
    return get32(b, at) | static_cast<std::uint64_t>(get32(b, at + 4)) << 32;
}
inline float get_float(Bytes b, std::size_t at) {
    const std::uint32_t word = get32(b, at);
    float value;
    std::memcpy(&value, &word, sizeof(value));
    return value;
}

using WritableBytes = std::span<std::uint8_t>;

inline void put16(WritableBytes b, std::size_t at, std::uint16_t value) {
    b[at] = static_cast<std::uint8_t>(value);
    b[at + 1] = static_cast<std::uint8_t>(value >> 8);
}
inline void put32(WritableBytes b, std::size_t at, std::uint32_t value) {
    put16(b, at, static_cast<std::uint16_t>(value));
    put16(b, at + 2, static_cast<std::uint16_t>(value >> 16));
}
inline void put64(WritableBytes b, std::size_t at, std::uint64_t value) {
    put32(b, at, static_cast<std::uint32_t>(value));
    put32(b, at + 4, static_cast<std::uint32_t>(value >> 32));
}
inline void put_float(WritableBytes b, std::size_t at, float value) {
    std::uint32_t word;
    std::memcpy(&word, &value, sizeof(word));
    put32(b, at, word);
}

} // namespace port::map
