#include "web_worker.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

#include "port/thread_name.h"

namespace port::achievements {

struct WebWorker::Shared {
    struct Asked {
        WebRequest request;
        Done done;
    };
    struct Answered {
        WebAnswer answer;
        Done done;
    };

    explicit Shared(Exchange with) : exchange(std::move(with)) {}

    const Exchange exchange;
    std::atomic<bool> stopping{false}; // (set under the lock; the exchange looks at it without)
    std::mutex lock;                   // (what is below)
    std::condition_variable wake, ended;
    std::deque<Asked> asked;
    std::optional<Done> on_its_way; // the request being exchanged; none once stop has answered it
    std::deque<Answered> answered;
    bool has_ended = false;
};

WebWorker::WebWorker(Exchange exchange)
    : shared_(std::make_shared<Shared>(std::move(exchange))), thread_([shared = shared_] { run(shared); }) {}

WebWorker::~WebWorker() { stop(); }

void WebWorker::ask(WebRequest request, Done done) {
    {
        std::lock_guard<std::mutex> hold(shared_->lock);
        if (shared_->stopping)
            shared_->answered.push_back({WebAnswer{}, std::move(done)});
        else
            shared_->asked.push_back({std::move(request), std::move(done)});
    }
    shared_->wake.notify_all();
}

void WebWorker::take_answers() {
    std::deque<Shared::Answered> ready;
    {
        std::lock_guard<std::mutex> hold(shared_->lock);
        ready.swap(shared_->answered);
    }
    for (const Shared::Answered &a : ready)
        a.done(a.answer); // (it may ask again)
}

void WebWorker::stop() {
    if (!thread_.joinable())
        return;
    bool has_ended;
    {
        std::unique_lock<std::mutex> hold(shared_->lock);
        shared_->stopping = true;
        shared_->wake.notify_all();
        has_ended = shared_->ended.wait_for(hold, kLongestStop, [this] { return shared_->has_ended; });
        if (shared_->on_its_way)
            shared_->answered.push_back({WebAnswer{}, std::move(*shared_->on_its_way)});
        shared_->on_its_way.reset();
        for (Shared::Asked &a : shared_->asked)
            shared_->answered.push_back({WebAnswer{}, std::move(a.done)});
        shared_->asked.clear();
    }
    if (has_ended)
        thread_.join();
    else
        thread_.detach();
    for (;;) {
        {
            std::lock_guard<std::mutex> hold(shared_->lock);
            if (shared_->answered.empty())
                return;
        }
        take_answers();
    }
}

// The thread
void WebWorker::run(const std::shared_ptr<Shared> &shared) {
    Shared &s = *shared;
    port_name_thread("kf4-cheevos");
    std::unique_lock<std::mutex> hold(s.lock);
    for (;;) {
        s.wake.wait(hold, [&s] { return s.stopping || !s.asked.empty(); });
        if (s.stopping)
            break;
        const WebRequest request = std::move(s.asked.front().request);
        s.on_its_way = std::move(s.asked.front().done);
        s.asked.pop_front();
        hold.unlock();
        WebAnswer answer = s.exchange(request, [&s] { return s.stopping.load(); });
        hold.lock();
        if (s.on_its_way)
            s.answered.push_back({std::move(answer), std::move(*s.on_its_way)});
        s.on_its_way.reset();
    }
    s.has_ended = true;
    s.ended.notify_all();
}

} // namespace port::achievements
