// The GS's input on its way to kf4-pc: the game's packets one after another in one message. The PS2 streams tens of
// thousands of them a second, most of a few dozen bytes; each alone cost a buffer, a lock and often a wake.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace pcr {

class GifPackets {
public:
    // game_bytes: the size of the game's packets the bytes stand for (smaller where known blocks are named in them:
    // known_uploads.h), in which the frames' stretches are counted (frame_interp.c's packet_bytes)
    struct Packet {
        int path;
        std::span<const uint8_t> bytes; // (the GifPackets', until more is added)
        size_t game_bytes;
    };

    void add(int path, std::span<const uint8_t> bytes, size_t game_bytes) {
        if (bytes_.empty()) {
            bytes_.reserve(FULL_BYTES);
        }
        bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
        ends_.push_back({path, bytes_.size(), game_bytes});
    }

    // The next packet not taken yet, in the order added; none when all are
    std::optional<Packet> take() {
        if (taken_ == ends_.size()) {
            return std::nullopt;
        }
        const End &e = ends_[taken_++];
        const size_t from = taken_bytes_;
        taken_bytes_ = e.at;
        return Packet{e.path, std::span<const uint8_t>(bytes_).subspan(from, e.at - from), e.game_bytes};
    }

    bool empty() const {
        return ends_.empty();
    }
    // Enough to be sent: about a tenth of a millisecond of kf4-pc's work
    bool full() const {
        return ends_.size() >= FULL_PACKETS || bytes_.size() >= FULL_BYTES;
    }
    bool all_taken() const {
        return taken_ == ends_.size();
    }
    size_t bytes() const {
        return bytes_.size();
    }
    size_t bytes_left() const {
        return bytes_.size() - taken_bytes_;
    }

private:
    static constexpr size_t FULL_PACKETS = 32;
    static constexpr size_t FULL_BYTES = size_t(16) << 10;
    struct End {
        int path;
        size_t at; // in bytes_, past the packet's last
        size_t game_bytes;
    };
    std::vector<uint8_t> bytes_;
    std::vector<End> ends_;
    size_t taken_ = 0, taken_bytes_ = 0;
};

} // namespace pcr
