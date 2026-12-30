// A player's sitting with RetroAchievements, over the site's client library (third_party/rcheevos): signing in, the
// game's set, each frame's look at the game, what is earned. It knows nothing of the port: memory, the network, what is
// earned and the kept login come and go through Hooks (tests/achievements_test.cpp has stand-ins).
//
// One thread, the caller's, for everything but Hooks::exchange, which the worker's thread calls.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace port::achievements {

struct Login {
    std::string user;
    std::string token; // (the site's, in place of the password)
};

struct WebRequest {
    std::string url;
    std::string form; // (posted when not empty, else a GET)
};

struct WebAnswer {
    int status = 0; // HTTP's; 0: no answer
    std::string body;
};

// Sends the request and waits for its answer, on the worker's thread; it may take seconds. Once `stopped` is true the
// answer is no longer wanted: to give up then, with none.
using Exchange = std::function<WebAnswer(const WebRequest &request, const std::function<bool()> &stopped)>;

enum class Stage {
    signed_out,
    signing_in,
    refused,      // the name or password was not taken (said: the site's words)
    sign_in_again, // the kept login is no longer good
    no_answer,    // the site cannot be reached, or is out of order; a kept login is tried again each minute
    loading,      // signed in, the set on its way
    unknown_disc, // the site has no set for this disc
    playing,
};

struct Status {
    Stage stage = Stage::signed_out;
    unsigned earned = 0, total = 0; // (playing)
    std::string said;               // the site's own words, when it said why
};

struct Hooks {
    // `bytes` of the game's memory at the site's address for them; how many were there (all or 0)
    std::function<std::uint32_t(std::uint32_t address, std::uint8_t *to, std::uint32_t bytes)> read_memory;
    Exchange exchange;
    std::function<void(const std::string &title, unsigned points)> earned;
    std::function<void()> all_earned;
    std::function<void(const std::optional<Login> &)> keep_login; // (signed in: keep it; none: forget it)
};

class Session {
public:
    // disc_hash: the site's hash of the disc played; host: another server than the site's (tests), or ""
    Session(Hooks hooks, std::string disc_hash, const std::string &host);
    ~Session(); // (a request on its way is given up)

    void sign_in(const std::string &user, const std::string &password);
    void resume(const Login &login);
    void sign_out();

    void frame(); // the game ran one more frame
    void idle();  // it is held still: answers are still taken
    void play_jumped();

    std::string user() const; // "" when not signed in
    Status status() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace port::achievements
