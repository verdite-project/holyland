#include "discord_publisher.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

#include "port/thread_name.h"

namespace port::discord {

namespace {

constexpr std::chrono::milliseconds kPoll{500}; // how often what Discord sent, and its closing, are looked for
constexpr std::size_t kMostEvents = 16;         // not taken yet

long process_id() {
#ifdef _WIN32
    return long(_getpid());
#else
    return long(getpid());
#endif
}

} // namespace

Publisher::Publisher(std::string application, Pace pace)
    : application_(std::move(application)), pace_(pace), thread_([this] { run(); }) {}

Publisher::~Publisher() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_all();
    thread_.join();
}

void Publisher::show(std::optional<Played> played) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        wanted_ = std::move(played);
    }
    changed_.notify_all();
}

void Publisher::listen() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        listening_ = true;
    }
    changed_.notify_all();
}

std::vector<Event> Publisher::take_events() {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(events_, {});
}

void Publisher::invite(std::string user_id) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        invited_.push_back(std::move(user_id));
    }
    changed_.notify_all();
}

void Publisher::run() {
    port_name_thread("kf4-discord");
    std::optional<Played> said;
    Clock::time_point next_try{}, next_send{};
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stopping_) {
        std::optional<Played> wanted = wanted_;
        const bool listening = listening_;
        const std::vector<std::string> invited = std::exchange(invited_, {});
        lock.unlock();
        Clock::time_point now = Clock::now();
        if (pipe_ == nullptr && (wanted || listening) && now >= next_try) {
            said.reset();
            next_try = now + pace_.retry;
            if (connect())
                std::printf("[discord] connected\n");
        }
        if (pipe_ != nullptr) {
            bool well = take_replies();
            if (well && wanted != said && (now >= next_send || !wanted)) {
                well = say(wanted);
                said = wanted;
                next_send = now + pace_.send_gap;
            }
            for (const std::string &user_id : invited)
                well = well && send(Opcode::frame, invite_json(user_id, ++nonce_));
            if (!well) {
                std::printf("[discord] the connection ended\n");
                pipe_.reset();
            }
        }
        lock.lock();
        changed_.wait_for(lock, std::min(kPoll, pace_.send_gap), [&] { return stopping_ || wanted_ != wanted || listening_ != listening || !invited_.empty(); });
    }
    lock.unlock();
    if (pipe_ != nullptr && said)
        send(Opcode::frame, activity_json(nullptr, process_id(), ++nonce_));
}

bool Publisher::connect() {
    for (int n = 0; n < kPipeCount; n++) {
        bool more = true;
        for (int attempt = 0; more; attempt++) {
            pipe_ = open_pipe(n, attempt, more);
            bool ready = false;
            if (pipe_ != nullptr && send(Opcode::handshake, handshake_json(application_)) && take_reply(ready) && ready &&
                subscribe())
                return true;
            pipe_.reset();
        }
    }
    return false;
}

// What friends do, told from now on (read_event)
bool Publisher::subscribe() {
    for (const char *event : kSubscriptions)
        if (!send(Opcode::frame, subscribe_json(event, ++nonce_)))
            return false;
    return true;
}

bool Publisher::say(const std::optional<Played> &played) {
    return send(Opcode::frame, activity_json(played ? &*played : nullptr, process_id(), ++nonce_));
}

// Everything Discord has sent; false when the connection is over
bool Publisher::take_replies() {
    while (pipe_->readable()) {
        bool answered;
        if (!take_reply(answered))
            return false;
    }
    return true;
}

// One message; `answered` for one that answers a command or the handshake. False when the connection is over.
bool Publisher::take_reply(bool &answered) {
    answered = false;
    std::optional<Header> header = read_header(pipe_->read(kHeaderSize));
    if (!header)
        return false;
    std::string json = pipe_->read(header->length);
    if (json.size() != header->length || header->opcode == Opcode::close)
        return false;
    if (header->opcode == Opcode::ping)
        return send(Opcode::pong, json);
    if (json.find("\"evt\":\"ERROR\"") != std::string::npos)
        std::printf("[discord] refused: %.200s\n", json.c_str());
    if (std::optional<Event> event = read_event(json)) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (events_.size() < kMostEvents)
            events_.push_back(std::move(*event));
    }
    answered = header->opcode == Opcode::frame;
    return true;
}

bool Publisher::send(Opcode opcode, std::string_view json) {
    return pipe_->write(frame(opcode, json));
}

} // namespace port::discord
