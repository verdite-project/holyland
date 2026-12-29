// The one thread that talks to the achievements' site ("kf4-cheevos"): requests in order, one at a time, each answer
// handed back on the thread that asked, when it takes them.
#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <thread>

#include "session.hpp"

namespace port::achievements {

class WebWorker {
public:
    using Done = std::function<void(const WebAnswer &)>;

    explicit WebWorker(Exchange exchange);
    ~WebWorker(); // (stop)
    WebWorker(const WebWorker &) = delete;
    WebWorker &operator=(const WebWorker &) = delete;

    // Every done is called once, whatever happens: the site's library frees what the request held in it. After stop
    // has returned nothing may be asked.
    void ask(WebRequest request, Done done);
    // Calls the done of every answer that has come, on this thread
    void take_answers();
    // Ends the thread and calls every done still owed, with no answer for the requests not answered. A done may ask
    // again meanwhile: it gets no answer. A request that does not give up when told to (Exchange) is waited for
    // kLongestStop, then left behind.
    void stop();

    static constexpr std::chrono::milliseconds kLongestStop{2000};

private:
    struct Shared; // (the thread's as well: one left behind outlives the worker)
    static void run(const std::shared_ptr<Shared> &shared);

    const std::shared_ptr<Shared> shared_;
    std::thread thread_;
};

} // namespace port::achievements
