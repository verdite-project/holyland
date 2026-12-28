// Ninja's progress lines and its failed step (build_log.h)
#include "build_log.h"

namespace launcher {

namespace {

constexpr std::size_t kFailedLinesKept = 40; // (one mistake in a header can print thousands)

bool starts_with(std::string_view line, std::string_view start) {
    return line.substr(0, start.size()) == start;
}

// a number at `at` up to `end`; moves `at` past it
std::optional<int> read_number(std::string_view line, std::size_t &at, char end) {
    int value = 0;
    std::size_t start = at;
    while (at < line.size() && line[at] >= '0' && line[at] <= '9') {
        if (value > 10000000)
            return std::nullopt;
        value = value * 10 + (line[at] - '0');
        at++;
    }
    if (at == start || at >= line.size() || line[at] != end)
        return std::nullopt;
    at++;
    return value;
}

} // namespace

std::optional<NinjaStep> ninja_step(std::string_view line) {
    if (line.empty() || line[0] != '[')
        return std::nullopt;
    std::size_t at = 1;
    auto done = read_number(line, at, '/');
    if (!done)
        return std::nullopt;
    auto total = read_number(line, at, ']');
    if (!total || *total == 0 || *done > *total)
        return std::nullopt;
    return NinjaStep{*done, *total};
}

void FailedStep::add(std::string_view line) {
    switch (at_) {
    case At::before:
        if (starts_with(line, "FAILED: ")) {
            lines_.emplace_back(line);
            at_ = At::command;
        }
        break;
    case At::command:
        at_ = At::output;
        break;
    case At::output:
        if (ninja_step(line) || starts_with(line, "FAILED: ") || starts_with(line, "ninja: "))
            at_ = At::after;
        else if (lines_.size() < kFailedLinesKept)
            lines_.emplace_back(line);
        break;
    case At::after:
        break;
    }
}

} // namespace launcher
