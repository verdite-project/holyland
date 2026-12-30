// What the build's output says: its progress (Ninja's "[12/3456] Building C object ..." lines) and what failed.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

struct NinjaStep {
    int done;
    int total;
};

// the step a line of Ninja's output reports, if it is one
std::optional<NinjaStep> ninja_step(std::string_view line);

// The first step that failed, picked out of the build's output as it comes: Ninja's "FAILED: ..." line and what the step
// printed, without its command. The steps already running finish after it, so the output's end seldom shows it.
class FailedStep {
public:
    void add(std::string_view line);
    const std::vector<std::string> &lines() const { return lines_; } // empty when no step failed

private:
    enum class At { before, command, output, after };
    At at_ = At::before;
    std::vector<std::string> lines_;
};

} // namespace launcher
