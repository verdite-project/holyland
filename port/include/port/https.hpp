// HTTPS GETs for the launcher (update checks and updates) and the game (a mod from the mods site:
// port/include/port/mod_link.hpp). One file per system: https_linux.cpp (the system's libcurl, loaded when first asked
// for: every desktop distribution has it) and https_windows.cpp (WinHTTP). C++17. Any thread.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace port {

// How far a download is: the bytes so far and the whole (0 when not known). Returning false stops it. On the
// downloading thread.
using HttpsProgress = std::function<bool(std::uint64_t done_bytes, std::uint64_t total_bytes)>;

// GET; the answer (at most 1 MB), or nullopt on any failure (no network, an error status, the time running out).
// `accept`: the Accept header's value, "" for none.
std::optional<std::string> https_get(std::string_view url, std::string_view user_agent, int timeout_ms,
                                     std::string_view accept);

// A request and whatever the server answered, an error's page too: a POST of `form` (URL-encoded) when it is not empty,
// else a GET. status 0: no answer, or one of more than 8 MB. `stopped` true gives the request up: on Linux and macOS
// within about a second, on Windows only between the parts of an answer.
struct HttpsAnswer {
    int status = 0;
    std::string body;
};
HttpsAnswer https_exchange(const std::string &url, const std::string &form, const std::string &user_agent,
                           int timeout_ms, const std::function<bool()> &stopped);

// GET into the file `to`, at most `max_bytes` (on Linux a file:// address works too, for tests); "" when it is all
// there, else why not, with nothing left at `to`
std::string https_download(std::string_view url, const std::filesystem::path &to, std::uint64_t max_bytes,
                           std::string_view user_agent, const HttpsProgress &progress);

} // namespace port
