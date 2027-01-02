// The thread that keeps Discord's program told what is played. It looks for Discord while there is something to show,
// says the newest at most every kSendGap, and says nothing twice. What Discord tells of friends who join waits for take_events.
#pragma once

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "discord_message.hpp"
#include "discord_pipe.hpp"

namespace port::discord {

// How long to wait between two tries to find Discord and between two updates
struct Pace {
    std::chrono::milliseconds retry{15000};
    std::chrono::milliseconds send_gap{4000}; // (Discord takes five updates in 20 seconds)
};

class Publisher {
public:
    explicit Publisher(std::string application, Pace pace = {});
    // Takes the presence away and ends the thread, within a few kPipeWaitMs
    ~Publisher();
    Publisher(const Publisher &) = delete;
    Publisher &operator=(const Publisher &) = delete;

    // (any thread) what to show from now on; nullopt: nothing
    void show(std::optional<Played> played);
    // (any thread) looks for Discord though there is nothing to show, to hear from it
    void listen();
    // (any thread) what came since the last call, the oldest first
    std::vector<Event> take_events();
    // (any thread) lets in who asked (Asker::user_id)
    void invite(std::string user_id);

private:
    using Clock = std::chrono::steady_clock;

    // The publisher's thread:
    void run();
    bool connect();
    bool subscribe();
    bool say(const std::optional<Played> &played);
    bool take_replies();
    bool take_reply(bool &answered);
    bool send(Opcode opcode, std::string_view json);

    const std::string application_;
    const Pace pace_;

    std::mutex mutex_; // those below, to stopping_
    std::condition_variable changed_;
    std::optional<Played> wanted_;
    bool listening_ = false;
    std::vector<Event> events_;
    std::vector<std::string> invited_;
    bool stopping_ = false;

    std::unique_ptr<Pipe> pipe_; // the thread's own, as is nonce_
    std::uint64_t nonce_ = 0;

    std::thread thread_; // last: it starts when the rest is made
};

} // namespace port::discord
