// When another player's machine said something, by its own clock. Packets come early and late, and are read only once a
// vblank: a step timed by when it came looks a third quicker or slower than it was walked.
#pragma once

#include <cstdint>

namespace port::coop {

class SenderClock {
public:
    // Something it said at `told_ms` of its clock came at `now_ms` of ours. False: its clock is not the one it was (the
    // first time; after a long stall), and the times it told before are not to be compared with those after.
    bool heard(std::uint32_t told_ms, std::uint32_t now_ms);
    // What its clock said, as far as is heard of it here, at `now_ms` of ours
    std::uint32_t at(std::uint32_t now_ms) const;

private:
    bool begun_ = false;
    std::uint32_t behind_ms_ = 0; // ours less its own, the way here included
    float more_ms_ = 0;           // and this: followed slowly, so that no step shows it
};

} // namespace port::coop
