#include "discord_pipe.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace port::discord {

namespace {

// Opened for overlapped calls, so that each can be given up after kPipeWaitMs
class NamedPipe final : public Pipe {
public:
    NamedPipe(HANDLE pipe, HANDLE done) : pipe_(pipe), done_(done) {}
    ~NamedPipe() override {
        CloseHandle(pipe_);
        CloseHandle(done_);
    }
    NamedPipe(const NamedPipe &) = delete;
    NamedPipe &operator=(const NamedPipe &) = delete;

    bool write(std::string_view bytes) override {
        while (!bytes.empty()) {
            OVERLAPPED call = started();
            DWORD n = finish(WriteFile(pipe_, bytes.data(), DWORD(bytes.size()), nullptr, &call), call);
            if (n == 0)
                return false;
            bytes.remove_prefix(n);
        }
        return true;
    }

    std::string read(std::size_t size) override {
        std::string bytes(size, '\0');
        std::size_t got = 0;
        while (got < size) {
            OVERLAPPED call = started();
            DWORD n = finish(ReadFile(pipe_, bytes.data() + got, DWORD(size - got), nullptr, &call), call);
            if (n == 0)
                break;
            got += n;
        }
        bytes.resize(got);
        return bytes;
    }

    bool readable() override {
        DWORD waiting = 0;
        return !PeekNamedPipe(pipe_, nullptr, 0, nullptr, &waiting, nullptr) || waiting > 0;
    }

private:
    OVERLAPPED started() {
        OVERLAPPED call{};
        call.hEvent = done_;
        ResetEvent(done_);
        return call;
    }

    // The bytes the call moved, 0 when it failed or took too long. It is over when this returns: the call's buffer
    // may go.
    DWORD finish(BOOL at_once, OVERLAPPED &call) {
        DWORD moved = 0;
        if (!at_once && GetLastError() != ERROR_IO_PENDING)
            return 0;
        if (WaitForSingleObject(done_, DWORD(kPipeWaitMs)) != WAIT_OBJECT_0)
            CancelIoEx(pipe_, &call);
        return GetOverlappedResult(pipe_, &call, &moved, TRUE) ? moved : 0;
    }

    HANDLE pipe_, done_;
};

} // namespace

std::unique_ptr<Pipe> open_pipe(int n, int, bool &more) {
    more = false;
    std::string path = "\\\\.\\pipe\\discord-ipc-" + std::to_string(n);
    HANDLE pipe = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OVERLAPPED, nullptr);
    if (pipe == INVALID_HANDLE_VALUE)
        return nullptr;
    HANDLE done = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (done == nullptr) {
        CloseHandle(pipe);
        return nullptr;
    }
    return std::make_unique<NamedPipe>(pipe, done);
}

} // namespace port::discord
