// Little-endian bytes for the co-op messages: a writer that appends, and a reader that fails once anything runs past
// the end and stays failed.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace port::coop {

class ByteWriter {
public:
    void u8(std::uint8_t value) { bytes_.push_back(value); }
    void u16(std::uint16_t value) { little(value, 2); }
    void u32(std::uint32_t value) { little(value, 4); }
    void f32(float value) {
        std::uint32_t bits;
        std::memcpy(&bits, &value, 4);
        u32(bits);
    }
    void raw(std::span<const std::uint8_t> bytes) { bytes_.insert(bytes_.end(), bytes.begin(), bytes.end()); }
    void text(std::string_view text) {
        u8(static_cast<std::uint8_t>(text.size()));
        bytes_.insert(bytes_.end(), text.begin(), text.end());
    }
    std::vector<std::uint8_t> take() { return std::move(bytes_); }

private:
    void little(std::uint32_t value, int count) {
        for (int i = 0; i < count; ++i)
            bytes_.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
    std::vector<std::uint8_t> bytes_;
};

class ByteReader {
public:
    explicit ByteReader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    std::uint8_t u8() { return static_cast<std::uint8_t>(little(1)); }
    std::uint16_t u16() { return static_cast<std::uint16_t>(little(2)); }
    std::uint32_t u32() { return little(4); }
    // A number no further from 0 than `most`; anything else, a NaN too, fails the read.
    float f32(float most) {
        const std::uint32_t bits = little(4);
        float value;
        std::memcpy(&value, &bits, 4);
        if (!(std::fabs(value) <= most)) {
            ok_ = false;
            return 0.0f;
        }
        return value;
    }
    std::span<const std::uint8_t> raw(std::size_t count) {
        if (!ok_ || count > bytes_.size() - at_) {
            ok_ = false;
            return {};
        }
        const auto taken = bytes_.subspan(at_, count);
        at_ += count;
        return taken;
    }
    std::string text() {
        const auto taken = raw(u8());
        return {taken.begin(), taken.end()};
    }
    std::size_t left() const { return ok_ ? bytes_.size() - at_ : 0; }
    bool ok() const { return ok_; }
    // Everything read was there and nothing is left over.
    bool done() const { return ok_ && at_ == bytes_.size(); }

private:
    std::uint32_t little(int count) {
        const auto taken = raw(static_cast<std::size_t>(count));
        std::uint32_t value = 0;
        for (std::size_t i = 0; i < taken.size(); ++i)
            value |= static_cast<std::uint32_t>(taken[i]) << (8 * i);
        return value;
    }
    std::span<const std::uint8_t> bytes_;
    std::size_t at_ = 0;
    bool ok_ = true;
};

} // namespace port::coop
