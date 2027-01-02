// When to try to get back into a room whose connection was lost. Pure: times are the caller's clock in milliseconds, which
// may come round.
#pragma once

#include <cstdint>

namespace port::coop {

class Rejoin {
public:
    // The service gives up the place of a player it stops hearing within a minute (PROTOCOL.md, "Staying in a room"): a host
    // that lost its network is not the room's first again before, and a full room has no place for a guest
    static constexpr std::uint32_t window_ms = 120000;
    static constexpr std::uint32_t first_ms = 1000, between_ms = 8000; // (one address has 30 tries a minute, for up to four players)
    static constexpr std::uint32_t try_most_ms = 30000; // a try that has not come to the host's world by then is given up
    static constexpr std::uint32_t spread_most_ms = 2000;

    // `spread_ms`: a guest's own, added to each wait, so that a room's guests do not all try at once and the host is first
    Rejoin(std::uint32_t lost_ms, std::uint32_t spread_ms) : lost_ms_(lost_ms), spread_ms_(spread_ms), next_ms_(lost_ms + first_ms + spread_ms) {}

    bool due(std::uint32_t now_ms) const { return !trying_ && reached(now_ms, next_ms_); }
    void tries(std::uint32_t now_ms) {
        trying_ = true;
        tried_ms_ = now_ms;
    }
    bool too_long(std::uint32_t now_ms) const { return trying_ && now_ms - tried_ms_ >= try_most_ms; }
    void failed(std::uint32_t now_ms) {
        trying_ = false;
        next_ms_ = now_ms + between_ms + spread_ms_;
    }
    // No more tries: it goes home. One under way is let finish
    bool over(std::uint32_t now_ms) const { return !trying_ && now_ms - lost_ms_ >= window_ms; }

private:
    static bool reached(std::uint32_t now_ms, std::uint32_t at_ms) { return static_cast<std::int32_t>(now_ms - at_ms) >= 0; }

    std::uint32_t lost_ms_, spread_ms_, next_ms_, tried_ms_ = 0;
    bool trying_ = false;
};

} // namespace port::coop
