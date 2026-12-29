// The one thread that talks to the achievements' site ("kf4-cheevos"): requests in order, one at a time, each answer
// handed back on the thread that asked, when it takes them.
#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

#include "session.hpp"

namespace port::achievements {

class WebWorker {
public:
    using Exchange = std::function<WebAnswer(const WebRequest &)>;
    using Done = std::function<void(const WebAnswer &)>;

    explicit WebWorker(Exchange exchange);
    ~WebWorker(); // (the request on its way is waited for, the ones behind it answered with none)
    WebWorker(const WebWorker &) = delete;
    WebWorker &operator=(const WebWorker &) = delete;

    void ask(WebRequest request, Done done);
    // Calls the done of every answer that has come, on this thread
    void take_answers();

private:
    struct Asked {
        WebRequest request;
        Done done;
    };
    struct Answered {
        WebAnswer answer;
        Done done;
    };
    void run();

    const Exchange exchange_;
    std::mutex lock_; // (what is below)
    std::condition_variable wake_;
    std::deque<Asked> asked_;
    std::deque<Answered> answered_;
    bool stop_ = false;
    std::thread thread_;
};

} // namespace port::achievements
