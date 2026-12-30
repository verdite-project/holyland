#include "discord_pipe.hpp"

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // (macOS: SO_NOSIGPIPE on the socket instead)
#endif

namespace port::discord {

namespace {

using Clock = std::chrono::steady_clock;

class SocketPipe final : public Pipe {
public:
    explicit SocketPipe(int fd) : fd_(fd) {}
    ~SocketPipe() override { ::close(fd_); }
    SocketPipe(const SocketPipe &) = delete;
    SocketPipe &operator=(const SocketPipe &) = delete;

    bool write(std::string_view bytes) override {
        Clock::time_point until = Clock::now() + std::chrono::milliseconds(kPipeWaitMs);
        while (!bytes.empty()) {
            if (!wait_for(POLLOUT, until))
                return false;
            ssize_t n = ::send(fd_, bytes.data(), bytes.size(), MSG_NOSIGNAL | MSG_DONTWAIT);
            if (n < 0 && (errno == EINTR || errno == EAGAIN))
                continue;
            if (n <= 0)
                return false;
            bytes.remove_prefix(std::size_t(n));
        }
        return true;
    }

    std::string read(std::size_t size) override {
        Clock::time_point until = Clock::now() + std::chrono::milliseconds(kPipeWaitMs);
        std::string bytes(size, '\0');
        std::size_t got = 0;
        while (got < size && wait_for(POLLIN, until)) {
            ssize_t n = ::recv(fd_, bytes.data() + got, size - got, MSG_DONTWAIT);
            if (n < 0 && (errno == EINTR || errno == EAGAIN))
                continue;
            if (n <= 0)
                break;
            got += std::size_t(n);
        }
        bytes.resize(got);
        return bytes;
    }

    bool readable() override { return wait_for(POLLIN, Clock::now()); }

private:
    bool wait_for(short event, Clock::time_point until) {
        for (;;) {
            pollfd wait{fd_, event, 0};
            auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now()).count();
            int ready = ::poll(&wait, 1, left > 0 ? int(left) : 0);
            if (ready < 0 && errno == EINTR)
                continue;
            return ready > 0;
        }
    }

    int fd_;
};

// The runtime folder, also under the Flatpak and Snap versions of Discord, then the temporary folders
std::vector<std::string> folders() {
    std::vector<std::string> out;
    const char *runtime = std::getenv("XDG_RUNTIME_DIR");
    if (runtime != nullptr && *runtime != 0) {
        for (const char *inside : {"", "/app/com.discordapp.Discord", "/snap.discord"})
            out.push_back(std::string(runtime) + inside);
    }
    for (const char *name : {"TMPDIR", "TMP", "TEMP"}) {
        const char *folder = std::getenv(name);
        if (folder != nullptr && *folder != 0)
            out.emplace_back(folder);
    }
    out.emplace_back("/tmp");
    return out;
}

} // namespace

std::unique_ptr<Pipe> open_pipe(int n, int attempt, bool &more) {
    const std::vector<std::string> in = folders();
    more = std::size_t(attempt) + 1 < in.size();
    if (std::size_t(attempt) >= in.size())
        return nullptr;
    std::string path = in[std::size_t(attempt)] + "/discord-ipc-" + std::to_string(n);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof(address.sun_path))
        return nullptr;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return nullptr;
    auto pipe = std::make_unique<SocketPipe>(fd);
#ifdef SO_NOSIGPIPE
    int on = 1;
    if (::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on)) != 0)
        return nullptr;
#endif
    if (::connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0)
        return nullptr;
    return pipe;
}

} // namespace port::discord
