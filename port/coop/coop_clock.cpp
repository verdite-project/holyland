#include "coop_clock.hpp"

#include <cmath>

namespace port::coop {
namespace {

constexpr float other_clock_ms = 500.0f;
constexpr float followed = 1.0f / 24.0f; // of what each message is off by

} // namespace

bool SenderClock::heard(std::uint32_t told_ms, std::uint32_t now_ms) {
    const auto off = static_cast<float>(static_cast<std::int32_t>(now_ms - told_ms - behind_ms_)) - more_ms_;
    if (!begun_ || std::fabs(off) > other_clock_ms) {
        begun_ = true;
        behind_ms_ = now_ms - told_ms;
        more_ms_ = 0;
        return false;
    }
    more_ms_ += off * followed;
    const float whole = std::trunc(more_ms_);
    behind_ms_ += static_cast<std::uint32_t>(static_cast<std::int32_t>(whole));
    more_ms_ -= whole;
    return true;
}

std::uint32_t SenderClock::at(std::uint32_t now_ms) const {
    return now_ms - behind_ms_ - static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(more_ms_)));
}

} // namespace port::coop
