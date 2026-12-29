// achievements_test.cpp: a sitting with RetroAchievements (port/achievements/session.hpp) over the site's own client
// library, with a stand-in for the site and a few bytes for the game
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "session.hpp"

using namespace port::achievements;

namespace {

int failures;

void check(bool good, const char *what) {
    if (!good) {
        std::printf("failed: %s\n", what);
        failures++;
    }
}

// The site: what it was asked, and its answers
class Site {
public:
    WebAnswer answer(const WebRequest &request) {
        std::lock_guard<std::mutex> hold(lock_);
        asked_.push_back(request.form);
        if (down)
            return {};
        const std::string &form = request.form;
        if (has(form, "r=login2")) {
            const bool good = has(form, "p=open+sesame") || has(form, "p=open%20sesame") || has(form, "t=TOKEN");
            return good ? WebAnswer{200, R"({"Success":true,"User":"Alfred","Token":"TOKEN","Score":1,"SoftcoreScore":2,)"
                                         R"("Messages":0,"Permissions":1,"AccountType":"Registered"})"}
                        : WebAnswer{401, R"({"Success":false,"Error":"Invalid user/password combination.",)"
                                         R"("Code":"invalid_credentials"})"};
        }
        if (has(form, "r=achievementsets") && has(form, "m=DISC"))
            return {200, R"({"Success":true,"GameId":2675,"Title":"King's Field IV","ConsoleId":21,"ImageIconUrl":"",)"
                         R"("RichPresenceGameId":2675,"RichPresencePatch":"","Sets":[{"AchievementSetId":1,)"
                         R"("GameId":2675,"Title":null,"Type":"core","ImageIconUrl":"","Achievements":[)"
                         R"({"ID":11,"Title":"First","Description":"","Flags":3,"Points":5,"MemAddr":"0xH0010=3",)"
                         R"("Author":"","BadgeName":"1","Created":1,"Modified":1},)"
                         R"({"ID":12,"Title":"Second","Description":"","Flags":3,"Points":10,)"
                         R"("MemAddr":"0xH0011=1.3.","Author":"","BadgeName":"1","Created":1,"Modified":1})"
                         R"(],"Leaderboards":[]}]})"};
        if (has(form, "r=achievementsets"))
            return {404, R"({"Success":false,"Error":"Unknown game","Code":"not_found"})"};
        if (has(form, "r=startsession"))
            return {200, R"({"Success":true,"Unlocks":[],"HardcoreUnlocks":[],"ServerNow":1000})"};
        if (has(form, "r=awardachievement"))
            return {200, R"({"Success":true,"Score":1,"SoftcoreScore":7,"AchievementID":11,"AchievementsRemaining":1})"};
        return {200, R"({"Success":true})"};
    }

    std::string first_with(const char *part) {
        std::lock_guard<std::mutex> hold(lock_);
        for (const std::string &form : asked_)
            if (has(form, part))
                return form;
        return {};
    }

    static bool has(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }
    bool down = false; // (set before a session is made)

private:
    std::mutex lock_;
    std::vector<std::string> asked_;
};

// A session on the site, and what it told its owner
struct Sitting {
    Site site;
    unsigned char memory[0x20] = {};
    std::vector<std::string> earned;
    std::optional<Login> kept;
    int forgotten = 0;
    std::unique_ptr<Session> session;

    explicit Sitting(const char *disc = "DISC", bool down = false) {
        site.down = down;
        Hooks hooks;
        hooks.read_memory = [this](std::uint32_t at, std::uint8_t *to, std::uint32_t bytes) {
            if (at + bytes > sizeof(memory))
                return 0u;
            std::memcpy(to, memory + at, bytes);
            return bytes;
        };
        hooks.exchange = [this](const WebRequest &request) { return site.answer(request); };
        hooks.earned = [this](const std::string &title, unsigned points) {
            earned.push_back(title + " " + std::to_string(points));
        };
        hooks.all_earned = [] {};
        hooks.keep_login = [this](const std::optional<Login> &login) {
            kept = login;
            forgotten += !login;
        };
        session = std::make_unique<Session>(std::move(hooks), disc, "http://stand-in.invalid");
    }

    // idles until it is so, at most 5 s
    bool until(const std::function<bool()> &so) {
        for (int i = 0; i < 1000; i++) {
            session->idle();
            if (so())
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return false;
    }
    bool until(Stage stage) {
        return until([this, stage] { return session->status().stage == stage; });
    }
};

void signed_in_and_earned() {
    Sitting s;
    s.session->sign_in("Alfred", "wrong");
    check(s.until(Stage::refused), "a wrong password is refused");
    check(s.session->status().said.find("Invalid") != std::string::npos, "in the site's words");
    check(!s.kept && s.session->user().empty(), "nothing kept");

    s.session->sign_in("Alfred", "open sesame");
    check(s.until(Stage::playing), "signed in and the set loaded");
    check(s.kept && s.kept->user == "Alfred" && s.kept->token == "TOKEN", "the token kept");
    check(s.session->user() == "Alfred", "the name");
    check(s.session->status().earned == 0 && s.session->status().total == 2, "none of two");

    for (int i = 0; i < 5; i++)
        s.session->frame();
    check(s.earned.empty(), "nothing earned yet");
    s.memory[0x10] = 3;
    s.session->frame();
    check(s.earned == std::vector<std::string>{"First 5"}, "earned as the game's memory says");
    check(s.session->status().earned == 1, "one of two");
    check(s.until([&s] { return !s.site.first_with("r=awardachievement").empty(); }), "the site told");
    check(Site::has(s.site.first_with("r=awardachievement"), "h=0"), "as casual");
    check(Site::has(s.site.first_with("r=startsession"), "h=0"), "the whole sitting casual");

    // (two of the three frames it wants, a load, two more: not earned until three after it)
    s.memory[0x11] = 1;
    s.session->frame();
    s.session->frame();
    s.session->play_jumped();
    s.session->frame();
    s.session->frame();
    check(s.earned.size() == 1, "a load forgets what was counted");

    s.session->sign_out();
    check(s.forgotten == 1 && !s.kept && s.session->user().empty(), "signed out, the login forgotten");
    check(s.session->status().stage == Stage::signed_out, "signed out");
}

void kept_login() {
    Sitting good;
    good.session->resume({"Alfred", "TOKEN"});
    check(good.until(Stage::playing), "the kept login signs in");
    check(!Site::has(good.site.first_with("r=login2"), "p="), "with no password");

    Sitting old;
    old.session->resume({"Alfred", "OLD"});
    check(old.until(Stage::sign_in_again), "a login no longer good says so");
    check(old.forgotten == 1 && old.session->user().empty(), "and is forgotten");
}

void no_set_and_no_site() {
    Sitting other("ANOTHER");
    other.session->sign_in("Alfred", "open sesame");
    check(other.until(Stage::unknown_disc), "a disc the site does not know");

    Sitting offline("DISC", true);
    offline.session->resume({"Alfred", "TOKEN"});
    check(offline.until(Stage::no_answer), "no network");
    check(offline.forgotten == 0 && offline.session->user() == "Alfred", "the login stays");
}

void ended_while_asking() {
    Sitting s;
    s.session->sign_in("Alfred", "open sesame");
    s.session.reset(); // (nothing lost or read after it: the sanitizers')
}

} // namespace

int main() {
    signed_in_and_earned();
    kept_login();
    no_set_and_no_site();
    ended_while_asking();
    std::printf("%d failures\n", failures);
    return failures != 0;
}
