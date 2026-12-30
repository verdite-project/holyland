// The local pipe Discord's program listens on: \\.\pipe\discord-ipc-N on Windows (discord_pipe_windows.cpp), a socket
// discord-ipc-N in the runtime folder elsewhere (discord_pipe_unix.cpp), N from 0 to 9.
//
// Used by one thread. No call waits longer than kPipeWaitMs, so a Discord that hangs cannot hold up the game's end.
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

namespace port::discord {

inline constexpr int kPipeCount = 10;
inline constexpr int kPipeWaitMs = 1000;

class Pipe {
public:
    virtual ~Pipe() = default;
    // Whether all of it was taken
    virtual bool write(std::string_view bytes) = 0;
    // Exactly `size` bytes; shorter when they did not come in time or the other end closed
    virtual std::string read(std::size_t size) = 0;
    // Whether something has come (or the other end closed, which read then tells)
    virtual bool readable() = 0;
};

// The n'th pipe; `attempt` counts the places it may be in, from 0. Null when nobody listens there; `more` says whether
// there are further places to try.
std::unique_ptr<Pipe> open_pipe(int n, int attempt, bool &more);

} // namespace port::discord
