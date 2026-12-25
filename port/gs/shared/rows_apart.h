// A picture's rows made on several threads at once: for the pictures drawn on the CPU when they are first shown (the
// finer fonts, words and buttons), which the picture being drawn waits for.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <system_error>
#include <thread>
#include <vector>

namespace pcr {

// Calls row(y) once for each y below rows, in any order and from several threads at once, back when all are done: each
// row's own work, written nowhere another row reads or writes. row does not throw.
template <class Row> void each_row_apart(uint32_t rows, const Row &row) {
    constexpr uint32_t most_threads = 8, rows_a_thread = 8; // (fewer rows a thread: starting it costs as much)
    const uint32_t threads =
        std::min({std::max(std::thread::hardware_concurrency(), 1u), most_threads, rows / rows_a_thread});
    std::atomic<uint32_t> next{0};
    auto work = [&] {
        for (uint32_t y = next++; y < rows; y = next++) {
            row(y);
        }
    };
    std::vector<std::thread> others;
    try {
        for (uint32_t i = 1; i < threads; i++) {
            others.emplace_back(work);
        }
    } catch (const std::system_error &) {
        // (no more threads to be had: those there are do it)
    }
    work();
    for (std::thread &t : others) {
        t.join();
    }
}

} // namespace pcr
