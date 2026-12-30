// discord_test.cpp: Discord Rich Presence (port/discord/): the messages, and the publisher's thread against a Discord
// made here, a socket in a folder of its own.
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "discord_message.hpp"
#include "discord_publisher.hpp"

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // (macOS)
#endif

using namespace port::discord;

namespace {

int failures;

void check(bool good, const char *what) {
    if (!good) {
        std::printf("failed: %s\n", what);
        failures++;
    }
}

bool has(const std::string &text, const char *part) {
    return text.find(part) != std::string::npos;
}

Played in_the_mines() {
    Played p;
    p.in_game = true;
    p.map = "Lower \"Mines\"";
    p.level = 12;
    p.hp = 34;
    p.hp_max = 90;
    p.mp = 5;
    p.mp_max = 20;
    p.to_next_level = 150;
    p.started_unix_s = 1700000000;
    return p;
}

void messages() {
    std::string bytes = frame(Opcode::frame, "{}");
    check(bytes == std::string("\1\0\0\0\2\0\0\0{}", 10), "a frame's bytes");
    auto header = read_header(bytes);
    check(header && header->opcode == Opcode::frame && header->length == 2, "a header read back");
    check(!read_header(std::string(7, '\0')), "a short header is refused");
    check(!read_header(std::string("\1\0\0\0\xFF\xFF\xFF\xFF", 8)), "a huge length is refused");
    check(!read_header(std::string("\x09\0\0\0\0\0\0\0", 8)), "an unknown opcode is refused");

    Played played = in_the_mines();
    std::string json = activity_json(&played, 7, 3);
    check(has(json, "\"details\":\"Level 12 \xC2\xB7 Lower \\\"Mines\\\"\""), "the level and the map, escaped");
    check(has(json, "HP 34/90 \xC2\xB7 MP 5/20 \xC2\xB7 150 EXP to next level"), "HP, MP and experience");
    check(has(json, "\"start\":1700000000"), "the start as a whole number");
    played.in_menu = true;
    played.map.clear();
    json = activity_json(&played, 7, 3);
    check(has(json, "\"details\":\"Level 12\"") && has(json, "\"state\":\"In the menu"), "no map, in the menu");
    Played title;
    json = activity_json(&title, 7, 3);
    check(has(json, "At the title screen") && !has(json, "\"state\""), "the title");
    check(!has(activity_json(nullptr, 7, 3), "activity\""), "taken away");
}

// Discord's end of the socket
class FakeDiscord {
public:
    explicit FakeDiscord(const std::string &path) : path_(path), listener_(::socket(AF_UNIX, SOCK_STREAM, 0)) {
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::snprintf(address.sun_path, sizeof(address.sun_path), "%s", path.c_str());
        check(::bind(listener_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0 &&
                  ::listen(listener_, 1) == 0,
              "the test's socket");
    }
    ~FakeDiscord() {
        hang_up();
        ::close(listener_);
        ::unlink(path_.c_str());
    }

    bool accept() {
        pollfd wait{listener_, POLLIN, 0};
        if (::poll(&wait, 1, 5000) <= 0)
            return false;
        client_ = ::accept(listener_, nullptr, nullptr);
        return client_ >= 0;
    }
    void hang_up() {
        if (client_ >= 0)
            ::close(client_);
        client_ = -1;
    }
    void send(Opcode opcode, const std::string &json) {
        std::string bytes = frame(opcode, json);
        check(::send(client_, bytes.data(), bytes.size(), MSG_NOSIGNAL) == ssize_t(bytes.size()), "the test's send");
    }
    // the next message's JSON, "" when none comes in 5 s
    std::string next(Opcode opcode) {
        auto header = read_header(take(kHeaderSize));
        if (!header || header->opcode != opcode)
            return "";
        return take(header->length);
    }

private:
    std::string take(std::size_t size) {
        std::string bytes(size, '\0');
        for (std::size_t got = 0; got < size;) {
            pollfd wait{client_, POLLIN, 0};
            ssize_t n = ::poll(&wait, 1, 5000) > 0 ? ::recv(client_, bytes.data() + got, size - got, 0) : 0;
            if (n <= 0)
                return "";
            got += std::size_t(n);
        }
        return bytes;
    }

    std::string path_;
    int listener_, client_ = -1;
};

void publishing(const std::string &folder) {
    using std::chrono::milliseconds;
    FakeDiscord discord(folder + "/discord-ipc-3");
    Played played = in_the_mines();
    {
        Publisher publisher("4242", Pace{milliseconds(50), milliseconds(50)});
        publisher.show(played);
        check(discord.accept(), "it connects");
        check(has(discord.next(Opcode::handshake), "\"client_id\":\"4242\""), "the handshake");
        discord.send(Opcode::frame, "{\"evt\":\"READY\"}");
        check(has(discord.next(Opcode::frame), "Level 12"), "the first activity");
        discord.send(Opcode::frame, "{\"evt\":null}");

        discord.send(Opcode::ping, "{\"n\":1}");
        check(discord.next(Opcode::pong) == "{\"n\":1}", "a ping is answered");

        played.level = 13;
        publisher.show(played);
        check(has(discord.next(Opcode::frame), "Level 13"), "a change is sent");

        discord.hang_up(); // Discord is closed and started again
        check(discord.accept(), "it connects again");
        check(has(discord.next(Opcode::handshake), "4242"), "the handshake again");
        discord.send(Opcode::frame, "{\"evt\":\"READY\"}");
        check(has(discord.next(Opcode::frame), "Level 13"), "the activity again");

        publisher.show(std::nullopt);
        std::string cleared = discord.next(Opcode::frame);
        check(!cleared.empty() && !has(cleared, "Level"), "the setting off takes it away");
        publisher.show(played);
        check(has(discord.next(Opcode::frame), "Level 13"), "and on again");
    }
    std::string last = discord.next(Opcode::frame);
    check(has(last, "SET_ACTIVITY") && !has(last, "Level"), "the end takes it away");
}

} // namespace

int main() {
    char folder[] = "/tmp/holyland-discord-XXXXXX";
    messages();
    if (::mkdtemp(folder) == nullptr) {
        std::printf("no folder for the test\n");
        return 1;
    }
    // (only here: a real Discord's pipe is not to be found by the test)
    for (const char *name : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"})
        ::setenv(name, folder, 1);
    publishing(folder);
    ::rmdir(folder);
    std::printf("%d failures\n", failures);
    return failures != 0;
}
