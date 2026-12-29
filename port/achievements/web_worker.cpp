#include "web_worker.hpp"

#include "port/thread_name.h"

namespace port::achievements {

WebWorker::WebWorker(Exchange exchange) : exchange_(std::move(exchange)), thread_([this] { run(); }) {}

WebWorker::~WebWorker() {
    {
        std::lock_guard<std::mutex> hold(lock_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
    take_answers();
    // (each done is called whatever happens: the site's library frees what the request held in it)
    for (const Asked &a : asked_)
        a.done(WebAnswer{});
}

void WebWorker::ask(WebRequest request, Done done) {
    {
        std::lock_guard<std::mutex> hold(lock_);
        if (stop_)
            return; // (asked again while the worker ends)
        asked_.push_back({std::move(request), std::move(done)});
    }
    wake_.notify_all();
}

void WebWorker::take_answers() {
    std::deque<Answered> ready;
    {
        std::lock_guard<std::mutex> hold(lock_);
        ready.swap(answered_);
    }
    for (const Answered &a : ready)
        a.done(a.answer); // (it may ask again)
}

void WebWorker::run() {
    port_name_thread("kf4-cheevos");
    std::unique_lock<std::mutex> hold(lock_);
    for (;;) {
        wake_.wait(hold, [this] { return stop_ || !asked_.empty(); });
        if (stop_)
            return;
        Asked next = std::move(asked_.front());
        asked_.pop_front();
        hold.unlock();
        WebAnswer answer = exchange_(next.request);
        hold.lock();
        answered_.push_back({std::move(answer), std::move(next.done)});
    }
}

} // namespace port::achievements
