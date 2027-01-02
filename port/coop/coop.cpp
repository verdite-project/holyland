// (port/include/port/coop.h) One mutex keeps it all: the menu's calls are short and none waits on the network.
#include "port/coop.h"

#include "coop_rejoin.hpp"
#include "coop_room.hpp"
#include "coop_wire.hpp"
#include "port/file_replace.h"
#include "port/host.h"
#include "port/own_text.h"
#include "port/player_ui.h"
#include "port/settings.h"
#include "port/teleport.h"
#include "port/version.h"

extern "C" {
#include "port/platform.h"
}

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

#if __has_include("build_rev.h")
#include "build_rev.h" // KF4_BUILD_REV (tools/build_rev.cmake)
#endif
#ifndef KF4_BUILD_REV
#define KF4_BUILD_REV "unknown"
#endif

namespace {

using namespace port::coop;

constexpr const char *kService = "https://verdite-online.voicedrew11.workers.dev";
constexpr std::uint32_t kListKeptMs = 30000; // (a menu closed and opened again asks the service for no new list)
constexpr unsigned kNoticeMs = 5000;
constexpr unsigned kCodeNoticeMs = 15000;
constexpr unsigned kStartingNoticeMs = 180000; // (until the next one)
constexpr std::uint32_t kClosingMs = 1000;     // a room left stays this long, so that what was said last goes out
constexpr auto kLastWords = std::chrono::milliseconds(300); // the same, as the program ends

// A room that was being played in, and whose connection is being made again
struct Lost {
    Rejoin rejoin;
    HostMemory memory; // a host's
    Rules rules;
    Welcome arrival;   // a guest's last
    std::string why;
    bool given_up = false;
};

struct Closing {
    std::unique_ptr<Room> room;
    std::uint32_t at_ms = 0;
};

struct State {
    std::mutex mutex;
    std::unique_ptr<Room> room;
    bool played = false;         // `room` has been played in
    std::optional<Lost> lost;    // `room` is then the try under way, if one is
    std::vector<Closing> closing;
    PortCoopRequest request = PORT_COOP_NO_REQUEST;
    bool hosting = false;
    std::string code;
    std::vector<Player> players; // as of the last poll
    std::uint32_t refused = 0;   // told of in the log
    PortCoopWait wait = PORT_COOP_WAIT_NONE; // what puts the request off
    std::string hosted_code;     // of the last room this player hosted
    std::string starting_notice; // what was last shown of a room that is starting
    PortCoopView view{};         // what port_coop_tell_view last said
    PeerId visit = 0;            // whom the menu asked to go to
    std::unique_ptr<RoomList> list;
    std::uint32_t list_wanted_ms = 0;
    std::array<std::optional<PublicRoom>, PORT_COOP_ROOMS_MOST> rooms; // the list's, each in its place while it is there
};

State &state() {
    static State kept;
    return kept;
}

std::uint32_t now_ms() {
    using namespace std::chrono;
    return static_cast<std::uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

const char *environment(const char *name) {
    const char *value = std::getenv(name);
    return value != nullptr && value[0] != '\0' ? value : nullptr;
}

std::string player_name() {
    const char *test = environment("KF4_COOP_NAME");
    const std::string name = test != nullptr ? test : port_settings.coop_name;
    return name_valid(name) ? name : "Player";
}

// A release's players meet by its version; a developer's build, only itself
std::string build() {
    return port_version[0] != '\0' ? port_version : KF4_BUILD_REV;
}

std::string tidy_code(const char *typed) {
    std::string code;
    for (const char *at = typed; *at != '\0' && code.size() < 32; ++at)
        if (*at != ' ' && *at != '-')
            code += *at >= 'a' && *at <= 'z' ? static_cast<char>(*at - 'a' + 'A') : *at;
    return code;
}

void tell_player(const std::string &text) {
    port_event("co-op: %s", text.c_str());
    port_player_ui_notice(text.c_str(), kNoticeMs);
}

std::filesystem::path folder() { return std::filesystem::path(port_data_dir()) / "coop"; }

// A random number of this install's, kept in the co-op folder; never 0
template <class Number> Number kept_number(const char *file_name) {
    const auto path = folder() / file_name;
    Number number = 0;
    if (std::FILE *file = std::fopen(path.string().c_str(), "rb")) {
        if (std::fread(&number, sizeof(number), 1, file) != 1)
            number = 0;
        std::fclose(file);
    }
    if (number == 0) {
        std::random_device random;
        number = static_cast<Number>(std::uint64_t{random()} << 32 | random() | 1u);
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        std::FILE *file = std::fopen(path.string().c_str(), "wb");
        bool ok = file != nullptr && std::fwrite(&number, sizeof(number), 1, file) == 1;
        if (file != nullptr)
            ok = std::fclose(file) == 0 && ok;
        if (!ok)
            port_event("co-op: %s cannot be written", path.string().c_str());
    }
    return number;
}

// Which this install's guests keep their characters under
std::uint32_t own_world() { return kept_number<std::uint32_t>("world.id"); }
// Which a host knows this player by, if it sent them away
std::uint64_t own_install() { return kept_number<std::uint64_t>("player.id"); }

std::filesystem::path kept_path(std::uint32_t world) {
    char name[40];
    std::snprintf(name, sizeof(name), "character-%08x.bin", static_cast<unsigned>(world));
    return folder() / name;
}

// What the room ends with (coop_room.cpp, coop_wire.cpp), for the translations: close() looks them up
[[maybe_unused]] constexpr const char *kEndings[] = {
    OWN_WORD("The co-op service cannot be reached."),
    OWN_WORD("The connection was lost."),
    OWN_WORD("The room is full."),
    OWN_WORD("The room is of another version of the game."),
    OWN_WORD("The co-op service refused."),
    OWN_WORD("That room code is taken. Try again."),
    OWN_WORD("No room has that code now."),
    OWN_WORD("The host has left."),
    OWN_WORD("The host sent you out of the room."),
    OWN_WORD("The connection is too slow to keep up with the host."),
    OWN_WORD("The host's world could not be read."),
    OWN_WORD("This computer's certificates could not be read, so the co-op service cannot be trusted."),
    OWN_WORD("That is not a room's code: they are 8 letters and digits."),
};

void close(State &s, const char *why) {
    if (why == nullptr && !s.starting_notice.empty())
        port_player_ui_notice("", 0);
    s.starting_notice.clear();
    if (why != nullptr)
        tell_player(port_own_text(why));
    if (s.room && s.hosting && s.room->stage() == Stage::playing) {
        s.room->tell_ended();
        s.closing.push_back({std::move(s.room), now_ms()});
    }
    s.room.reset();
    s.played = false;
    s.lost.reset();
    s.players.clear();
    s.view = {};
    s.visit = 0;
    s.code.clear();
    s.request = PORT_COOP_NO_REQUEST;
}

bool in_or_asked(const State &s) { return s.room || s.lost || s.request == PORT_COOP_OPEN_ROOM; }
bool hosts(const State &s) { return s.hosting && (s.room || s.lost || s.request == PORT_COOP_OPEN_ROOM); }

std::string service() {
    const char *test = environment("KF4_COOP_SERVICE");
    return test != nullptr ? test : kService;
}

std::string map_name(int map) {
    const char *name = port_teleport_map_name(map);
    if (name[0] != '\0')
        return port_own_text(name);
    char number[16];
    std::snprintf(number, sizeof(number), "%03d", map);
    return number;
}

void forget_list(State &s) {
    s.list.reset();
    s.rooms = {};
}

// Each room in the place it had: a row does not become another room's as the player chooses it
void place_rooms(State &s) {
    std::vector<PublicRoom> listed = s.list->rooms();
    for (auto &place : s.rooms) {
        const auto same = std::ranges::find_if(listed, [&](const PublicRoom &each) { return place && each.code == place->code; });
        if (same == listed.end()) {
            place.reset();
        } else {
            place = std::move(*same);
            listed.erase(same);
        }
    }
    std::ranges::stable_partition(listed, [](const PublicRoom &each) { return each.players < each.most; });
    auto next = listed.begin();
    for (auto &place : s.rooms)
        if (!place && next != listed.end())
            place = std::move(*next++);
}

PortCoopRules told(const Rules &rules) {
    return {rules.enemy_health, rules.longest_wait, static_cast<std::uint8_t>(rules.go_to_friend), rules.enemy_damage};
}

// Those this player hosts with
Rules own_rules() {
    Rules rules;
    rules.enemy_health = static_cast<std::uint8_t>(port_settings.coop_enemy_health);
    rules.longest_wait = static_cast<std::uint8_t>(port_settings.coop_longest_wait);
    rules.go_to_friend = port_settings.coop_go_to_friend != 0;
    rules.enemy_damage = static_cast<std::uint8_t>(port_settings.coop_enemy_damage);
    return rules;
}
static_assert(enemy_healths == PORT_COOP_ENEMY_HEALTH_COUNT && longest_waits == PORT_COOP_LONGEST_WAIT_COUNT && enemy_damages == PORT_COOP_ENEMY_DAMAGE_COUNT);

// How far a room that is asked for or opening has come; empty: it is open
std::string starting_words(const State &s) {
    if (s.lost && !(s.room && s.room->stage() == Stage::arriving))
        return s.lost->given_up ? "" : port_own_text(OWN_WORD("Connection lost. Reconnecting..."));
    if (!s.room) {
        if (s.request != PORT_COOP_OPEN_ROOM)
            return "";
        if (s.wait == PORT_COOP_WAIT_GAME)
            return port_own_text(OWN_WORD("Load or start a game to host"));
        return port_own_text(s.wait == PORT_COOP_WAIT_EVENT ? OWN_WORD("Waiting for the current event to end") : OWN_WORD("Connecting..."));
    }
    switch (s.room->stage()) {
    case Stage::connecting: return port_own_text(OWN_WORD("Connecting..."));
    case Stage::waiting:
    case Stage::arriving: return port_own_text(OWN_WORD("Loading the host's world..."));
    case Stage::playing:
    case Stage::over: break;
    }
    return "";
}

std::string grouped(const std::string &code) { return code.substr(0, 4) + "-" + code.substr(4); }

void show_open_room(State &s) {
    s.hosted_code = s.code;
    const std::string code = grouped(s.code);
    char text[160];
    std::snprintf(text, sizeof(text), port_own_text(port_player_ui_copy(code.c_str()) ? OWN_WORD("Room open. Code copied: %s") : OWN_WORD("Room open. Code: %s")), code.c_str());
    port_event("co-op: the room is open");
    port_player_ui_notice(text, kCodeNoticeMs);
}

// Over the game, each step of a room's start once; then a host's code, or nothing
void show_start(State &s) {
    const std::string now = starting_words(s);
    if (now == s.starting_notice)
        return;
    s.starting_notice = now;
    if (!now.empty())
        port_player_ui_notice(now.c_str(), kStartingNoticeMs);
    else if (s.hosting && s.room)
        show_open_room(s);
    else
        port_player_ui_notice("", 0);
}

// Who came and went, for the notices
void note_players(State &s, std::vector<Player> now) {
    const auto has = [](const std::vector<Player> &players, PeerId peer) {
        return std::ranges::any_of(players, [&](const Player &each) { return each.peer == peer; });
    };
    char text[160];
    for (const Player &each : now)
        if (!has(s.players, each.peer)) {
            std::snprintf(text, sizeof(text), port_own_text(OWN_WORD("%s has joined")), each.name.c_str());
            tell_player(text);
        }
    for (const Player &each : s.players)
        if (!has(now, each.peer)) {
            std::snprintf(text, sizeof(text), port_own_text(OWN_WORD("%s has left")), each.name.c_str());
            tell_player(text);
        }
    s.players = std::move(now);
}

// ---- A connection that was lost ---------------------------------------------------------------------------------------

bool open_room(State &s, std::string &why, HostMemory memory) {
    const bool listed = s.hosting && room_code_public(s.code);
    auto wire = open_wire({service(), build(), s.code, listed ? listed_name(player_name()) : ""}, why);
    if (!wire)
        return false;
    s.refused = 0;
    s.room = std::make_unique<Room>(std::move(wire), Hello{player_name(), own_install()}, s.hosting, std::move(memory));
    return true;
}

// The room, or a try at being in it again, is over, and there will be another try
void lose_room(State &s, std::uint32_t now) {
    if (s.lost) {
        s.lost->rejoin.failed(now);
    } else {
        std::random_device random;
        const std::uint32_t spread = s.hosting ? 0 : random() % Rejoin::spread_most_ms;
        s.lost.emplace(Lost{Rejoin(now, spread), s.room->memory(), s.room->rules(), s.room->arrival(), s.room->why()});
    }
    port_event("co-op: out of the room: %s", s.room->why().empty() ? "no answer" : s.room->why().c_str());
    if (s.hosting) // (its game goes on, and is not to wait for the connections to close)
        s.closing.push_back({std::move(s.room), now});
    s.room.reset(); // (a guest's at once: while it is there, it may be the room's first and keep the host out)
    s.players.clear();
    s.view = {};
    s.visit = 0;
}

void back_in(State &s) {
    s.lost.reset();
    s.played = true;
    s.starting_notice.clear();
    tell_player(port_own_text(OWN_WORD("Reconnected")));
}

void go_back_in(State &s, Lost &lost, std::uint32_t now) {
    if (lost.given_up)
        return;
    if (s.room) {
        const Stage stage = s.room->stage();
        if (stage == Stage::playing) {
            back_in(s); // (a host; a guest by port_coop_arrived)
            return;
        }
        const bool arriving = stage == Stage::arriving;
        const bool another = arriving && !s.hosting && s.room->arrival().world != lost.arrival.world; // (someone else's, of the same code)
        if (another || (!arriving && lost.rejoin.too_long(now)))
            lose_room(s, now);
        return;
    }
    if (lost.rejoin.over(now)) {
        lost.given_up = true;
        return;
    }
    std::string why;
    if (lost.rejoin.due(now)) {
        lost.rejoin.tries(now);
        if (!open_room(s, why, lost.memory))
            lost.rejoin.failed(now);
    }
}

void look_after_room(State &s, std::uint32_t now) {
    std::erase_if(s.closing, [&](const Closing &each) { return now - each.at_ms >= kClosingMs; });
    if (s.room && s.room->stage() == Stage::playing)
        s.played = s.played || !s.lost;
    if (s.room && s.room->stage() == Stage::over) {
        if (s.room->ending() == Ending::lost && (s.played || s.lost))
            lose_room(s, now);
        else
            s.lost.reset(); // (for good: port_coop_stage says so)
    }
    if (s.lost)
        go_back_in(s, *s.lost, now);
}

// The program ends with a room open: the others are not to wait for it to come back
void say_ended_at_exit() {
    State &s = state();
    const std::unique_lock lock(s.mutex, std::try_to_lock);
    if (!lock || !s.room || !s.hosting || s.players.empty())
        return;
    s.room->tell_ended();
    std::this_thread::sleep_for(kLastWords);
}

// KF4_COOP_HOST=CODE or KF4_COOP_JOIN=CODE, from the vblank KF4_COOP_AT on: a room without the menu
void ask_for_test() {
    static bool asked = false;
    const char *at = environment("KF4_COOP_AT");
    if (asked || (at != nullptr && port_vblank_count() < std::strtoull(at, nullptr, 10)))
        return;
    asked = true;
    if (environment("KF4_COOP_HOST") != nullptr)
        port_coop_ask_host();
    else if (const char *code = environment("KF4_COOP_JOIN"))
        port_coop_ask_join(code);
}

const char *kept_text(std::string text) {
    thread_local std::string kept;
    kept = std::move(text);
    return kept.c_str();
}

// By seat (Room::seat_of): sky blue, orange, green, pink
constexpr PortCoopColour kColours[players_most] = {{80, 165, 255}, {255, 150, 40}, {60, 205, 120}, {250, 125, 200}};
constexpr PortCoopColour kNoColour = {255, 255, 255};

PortCoopColour colour_of(const State &s, PeerId peer) {
    const std::optional<int> seat = s.room ? s.room->seat_of(peer) : std::nullopt;
    return seat ? kColours[*seat] : kNoColour;
}

} // namespace

// ---- The player menu ------------------------------------------------------------------------------------------------

int port_coop_available(void) { return 1; }

PortCoopState port_coop_state(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.lost)
        return PORT_COOP_STARTING;
    if (!s.room)
        return s.request == PORT_COOP_OPEN_ROOM ? PORT_COOP_STARTING : PORT_COOP_OFF;
    return s.room->stage() == Stage::playing ? PORT_COOP_IN_ROOM : PORT_COOP_STARTING;
}

int port_coop_hosting(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return hosts(s);
}

int port_coop_public(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return in_or_asked(s) ? room_code_public(s.code) : port_settings.coop_public != 0;
}

PortCoopRooms port_coop_want_rooms(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    s.list_wanted_ms = now_ms();
    if (s.room || s.lost)
        return PORT_COOP_ROOMS_LOADING;
    if (!s.list)
        s.list = open_room_list(service(), build());
    if (!s.list)
        return PORT_COOP_ROOMS_FAILED;
    switch (s.list->state()) {
    case RoomList::State::loading: return PORT_COOP_ROOMS_LOADING;
    case RoomList::State::listing: place_rooms(s); return PORT_COOP_ROOMS_LISTED;
    case RoomList::State::failed: break;
    }
    s.rooms = {};
    return PORT_COOP_ROOMS_FAILED;
}

void port_coop_retry_rooms(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    forget_list(s);
}

int port_coop_public_room(int n, PortCoopPublicRoom *out) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (n < 0 || static_cast<std::size_t>(n) >= s.rooms.size() || !s.rooms[n])
        return 0;
    const PublicRoom &room = *s.rooms[n];
    *out = {};
    std::snprintf(out->code, sizeof(out->code), "%s", room.code.c_str());
    std::snprintf(out->host, sizeof(out->host), "%s", room.host.c_str());
    out->players = room.players;
    out->most = room.most;
    if (room.listing) {
        std::snprintf(out->where, sizeof(out->where), "%s", map_name(room.listing->map).c_str());
        out->rules_known = 1;
        out->rules = told(room.listing->rules);
    }
    return 1;
}

void port_coop_ask_host(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room || s.lost)
        return;
    const char *test = environment("KF4_COOP_HOST");
    s.hosting = true;
    s.code = test != nullptr && room_code_valid(test) ? test : port_settings.coop_public != 0 ? new_public_code() : new_private_code();
    s.request = PORT_COOP_OPEN_ROOM;
    s.wait = PORT_COOP_WAIT_NONE;
    show_start(s);
}

void port_coop_ask_join(const char *code) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    const std::string tidy = tidy_code(code);
    if (s.room || s.lost || !room_code_valid(tidy))
        return;
    s.hosting = false;
    s.code = tidy;
    s.request = PORT_COOP_OPEN_ROOM;
    s.wait = PORT_COOP_WAIT_NONE;
    show_start(s);
}

void port_coop_ask_leave(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room || s.lost)
        s.request = PORT_COOP_LEAVE_ROOM;
    else
        close(s, nullptr);
}

int port_coop_code_valid(const char *code) { return room_code_valid(tidy_code(code)); }

int port_coop_code_own(const char *code) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return tidy_code(code) == s.hosted_code;
}

const char *port_coop_code(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return kept_text(s.code);
}

int port_coop_party(PortCoopParty *out) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room || s.room->stage() != Stage::playing)
        return 0;
    const int players = 1 + static_cast<int>(s.players.size()), most = static_cast<int>(players_most);
    *out = {s.room->host(), players, most, s.hosting && players < most};
    return 1;
}

const char *port_coop_status(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room && s.room->stage() == Stage::playing)
        return s.players.empty() ? port_own_text(OWN_WORD("Waiting for others to join.")) : "";
    return kept_text(starting_words(s));
}

int port_coop_player_name(int n, char *name, size_t size) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (n < 0 || static_cast<std::size_t>(n) >= s.players.size())
        return 0;
    std::snprintf(name, size, "%s", s.players[n].name.c_str());
    return 1;
}

PortCoopColour port_coop_player_colour(int n) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return n >= 0 && static_cast<std::size_t>(n) < s.players.size() ? colour_of(s, s.players[n].peer) : kNoColour;
}

void port_coop_ask_send_away(int n) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room && n >= 0 && static_cast<std::size_t>(n) < s.players.size())
        s.room->send_away(s.players[n].peer);
}

void port_coop_ask_visit(int n) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room && n >= 0 && static_cast<std::size_t>(n) < s.players.size())
        s.visit = s.players[n].peer;
}

void port_coop_rules(PortCoopRules *rules) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    *rules = told(s.hosting || !(s.room || s.lost) ? own_rules() : s.lost ? s.lost->rules : s.room->rules());
}

// ---- Over the game ------------------------------------------------------------------------------------------------

int port_coop_friend(int n, PortCoopFriend *out) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.view.hud_shown || n < 0 || static_cast<std::size_t>(n) >= s.players.size() || !s.players[n].heard)
        return 0;
    const Player &from = s.players[n];
    *out = {};
    std::snprintf(out->name, sizeof(out->name), "%s", from.name.c_str());
    if (from.pose.map != s.view.map)
        std::snprintf(out->where, sizeof(out->where), "%s", map_name(from.pose.map).c_str());
    out->colour = colour_of(s, from.peer);
    out->health = from.pose.health;
    out->state = !from.here ? PORT_COOP_FRIEND_SILENT : from.pose.act == PORT_COOP_ACT_DOWN ? PORT_COOP_FRIEND_DOWN : PORT_COOP_FRIEND_UP;
    return 1;
}

PortCoopFall port_coop_fall(char *name, size_t size, unsigned int *next_button) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    int standing = 0;
    if (size > 0)
        name[0] = '\0';
    for (const Player &each : s.players) {
        if (each.peer == s.view.watched)
            std::snprintf(name, size, "%s", each.name.c_str());
        standing += each.here && each.pose.act != PORT_COOP_ACT_DOWN;
    }
    *next_button = standing > 1 ? s.view.next_button : 0;
    return s.view.fall;
}

// ---- The game ---------------------------------------------------------------------------------------------------------

PortCoopRequest port_coop_request(void) {
    State &s = state();
    ask_for_test();
    const std::lock_guard lock(s.mutex);
    return s.request;
}

void port_coop_open(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    std::string why;
    forget_list(s);
    s.request = PORT_COOP_NO_REQUEST;
    s.played = false;
    if (!open_room(s, why, {})) {
        close(s, why.c_str());
        return;
    }
    static bool at_exit = false;
    if (!at_exit)
        at_exit = std::atexit(say_ended_at_exit) == 0;
}

void port_coop_cannot_open_yet(PortCoopWait why) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.request != PORT_COOP_OPEN_ROOM || s.wait == why)
        return;
    s.wait = why;
    show_start(s);
}

void port_coop_close(const char *why) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room && why == nullptr && s.room->stage() == Stage::over)
        why = s.room->why().c_str();
    if (s.lost && why == nullptr && s.lost->given_up)
        why = s.lost->why.c_str();
    const std::string kept = why != nullptr ? why : "";
    close(s, kept.empty() ? nullptr : kept.c_str());
}

int port_coop_holds_game(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return s.lost && !s.hosting && !s.lost->given_up && s.request == PORT_COOP_NO_REQUEST && !(s.room && s.room->stage() == Stage::arriving);
}

PortCoopStage port_coop_stage(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.lost && !(s.room && s.room->stage() == Stage::arriving))
        return s.lost->given_up ? PORT_COOP_STAGE_OVER : PORT_COOP_STAGE_REJOINING;
    if (!s.room)
        return PORT_COOP_STAGE_NONE;
    switch (s.room->stage()) {
    case Stage::connecting:
    case Stage::waiting: return PORT_COOP_STAGE_WAITING;
    case Stage::arriving: return PORT_COOP_STAGE_ARRIVING;
    case Stage::playing: return PORT_COOP_STAGE_PLAYING;
    case Stage::over: break;
    }
    return PORT_COOP_STAGE_OVER;
}

int port_coop_poll(int may_change_world) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    const std::uint32_t now = now_ms();
    if (s.list && now - s.list_wanted_ms > kListKeptMs)
        forget_list(s);
    if (s.room) {
        s.room->set_rules(own_rules());
        s.room->poll(now, may_change_world != 0);
    }
    look_after_room(s, now);
    if (s.lost)
        show_start(s);
    if (!s.room)
        return 0;
    if (s.room->stage() != Stage::over) {
        show_start(s);
        note_players(s, s.room->players(now));
    }
    if (s.room->refused() >= s.refused * 2 + 1) { // (at 1, 3, 7...: a peer that floods does not fill the log)
        s.refused = s.room->refused();
        port_event("co-op: %u messages refused so far", static_cast<unsigned>(s.refused));
    }
    return s.room->take_world_changed();
}

void port_coop_share(const PortCoopRegion *regions, int count) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return;
    std::vector<Region> shared;
    for (int i = 0; i < count; ++i) {
        const std::span bytes(static_cast<const std::uint8_t *>(regions[i].bytes), regions[i].size);
        if (!region_valid(static_cast<RegionKind>(regions[i].kind), bytes)) // (a rule that this game's own data breaks)
            port_event("co-op: part %d of the world is not as it should be", i);
        shared.push_back({{static_cast<std::uint8_t *>(regions[i].bytes), regions[i].size}, static_cast<RegionKind>(regions[i].kind)});
    }
    s.room->share(std::move(shared));
}
static_assert(static_cast<int>(RegionKind::state) == PORT_COOP_STATE && static_cast<int>(RegionKind::counts) == PORT_COOP_COUNTS &&
              static_cast<int>(RegionKind::dropped_items) == PORT_COOP_DROPPED_ITEMS &&
              static_cast<int>(RegionKind::trigger_items) == PORT_COOP_TRIGGER_ITEMS && static_cast<int>(RegionKind::totals) == PORT_COOP_TOTALS &&
              static_cast<int>(RegionKind::spell_levels) == PORT_COOP_SPELL_LEVELS && static_cast<int>(RegionKind::gear) == PORT_COOP_GEAR);

int port_coop_shared(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return s.room && s.room->shared();
}

void port_coop_stand(const PortCoopPlace *place) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    static const std::uint32_t world = own_world();
    if (s.room) {
        Welcome where = {world, place->map, {place->place[0], place->place[1], place->place[2]}, place->heading};
        s.room->stand(where);
    }
}

uint32_t port_coop_arrival(PortCoopPlace *place) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return 0;
    const Welcome &at = s.room->arrival();
    *place = {at.map, {at.place[0], at.place[1], at.place[2]}, at.heading};
    return at.world;
}

int port_coop_arrival_stays(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return s.room && s.lost && s.room->arrival().world == s.lost->arrival.world && s.room->arrival().wipes == s.lost->arrival.wipes;
}

void port_coop_arrived(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return;
    s.room->arrived();
    if (s.lost && s.room->stage() == Stage::playing)
        back_in(s);
}

void port_coop_tell_pose(const PortCoopPose *pose) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return;
    Pose told;
    told.told_ms = pose->told_ms;
    told.map = pose->at.map;
    told.place = {pose->at.place[0], pose->at.place[1], pose->at.place[2]};
    told.heading = pose->at.heading;
    told.act = pose->act;
    told.act_count = pose->act_count;
    told.act_frame = pose->act_frame;
    told.look = pose->look;
    told.hurt = pose->hurt != 0;
    told.health = pose->health;
    told.fighting = pose->fighting != 0;
    told.worn = {pose->worn[0], pose->worn[1], pose->worn[2], pose->worn[3], pose->worn[4], pose->worn[5]};
    s.room->tell(told);
}

void port_coop_tell_creatures(uint8_t map, const PortCoopCreature *creatures, int count) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return;
    for (int first = 0; first < count; first += static_cast<int>(creatures_most)) {
        Creatures told;
        told.map = map;
        for (int i = first; i < std::min(count, first + static_cast<int>(creatures_most)); ++i) {
            const PortCoopCreature &c = creatures[i];
            told.creatures.push_back({c.spawn, c.type, {c.place[0], c.place[1], c.place[2]}, c.heading, c.motion, c.motion_count, c.hit_points, c.distance});
        }
        s.room->tell(told);
    }
}

void port_coop_tell_hit(uint8_t map, uint8_t spawn, uint8_t type, int damage) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room && damage > 0)
        s.room->tell(Hit{map, spawn, type, static_cast<std::uint16_t>(std::min(damage, 9999))});
}

void port_coop_tell_shot(const PortCoopShot *shot) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.room->tell(Shot{shot->map, shot->spawn, shot->type, shot->magic, {shot->place[0], shot->place[1], shot->place[2]}, shot->heading, shot->pitch});
}

void port_coop_tell_cast(const PortCoopCast *cast) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.room->tell(Cast{cast->told_ms, cast->map, cast->magic, cast->strength, {cast->place[0], cast->place[1], cast->place[2]}, cast->heading, cast->pitch});
}

void port_coop_tell_world(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.room->tell_world();
}

void port_coop_ask_save(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.room->ask_save();
}

void port_coop_tell_saved(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.room->tell_saved();
}

void port_coop_wipe(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.room->wipe();
}

void port_coop_welcome_all(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.room->welcome_all();
}

void port_coop_tell_view(const PortCoopView *view) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    s.view = s.room ? *view : PortCoopView{};
}

int port_coop_take_visit(uint64_t *peer) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    *peer = s.visit;
    s.visit = 0;
    return *peer != 0;
}

int port_coop_take_save(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return s.room && s.room->take_save();
}

int port_coop_take_saved(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return s.room && s.room->take_saved();
}

int port_coop_take_wipe(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return s.room && s.room->take_wipe();
}

int port_coop_next_hit(uint8_t *map, uint8_t *spawn, uint8_t *type, int *damage) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    const auto hit = s.room ? s.room->next_hit() : std::nullopt;
    if (!hit)
        return 0;
    *map = hit->map;
    *spawn = hit->spawn;
    *type = hit->type;
    *damage = hit->damage;
    return 1;
}

int port_coop_next_shot(PortCoopShot *shot) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    const auto next = s.room ? s.room->next_shot() : std::nullopt;
    if (!next)
        return 0;
    *shot = {next->map, next->spawn, next->type, next->magic, {next->place[0], next->place[1], next->place[2]}, next->heading, next->pitch};
    return 1;
}

int port_coop_next_cast(PortCoopCast *cast, uint64_t *peer) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    const auto next = s.room ? s.room->next_cast(now_ms()) : std::nullopt;
    if (!next)
        return 0;
    const Cast &from = next->cast;
    *cast = {from.told_ms, from.map, from.magic, from.strength, {from.place[0], from.place[1], from.place[2]}, from.heading, from.pitch};
    *peer = next->by;
    return 1;
}

void port_coop_tell_news(const PortCoopNews *news) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return;
    const News told{static_cast<std::uint8_t>(news->what), static_cast<std::uint16_t>(news->item), static_cast<std::uint8_t>(news->count), news->gold};
    if (decode(encode(told))) // (what the others would refuse is not worth telling)
        s.room->tell(told);
}

int port_coop_next_news(PortCoopNews *news) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    const auto next = s.room ? s.room->next_news() : std::nullopt;
    if (!next)
        return 0;
    *news = {static_cast<PortCoopNewsKind>(next->news.what), next->news.item, next->news.count, next->news.gold, {}};
    std::snprintf(news->name, sizeof(news->name), "%s", next->by.c_str());
    return 1;
}

void port_coop_wear(const uint16_t gear[PORT_COOP_GEAR_SLOTS]) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return;
    Gear worn;
    std::copy_n(gear, worn.size(), worn.begin());
    if (gear_valid(worn))
        s.room->wear(worn);
}
static_assert(std::tuple_size_v<Gear> == PORT_COOP_GEAR_SLOTS && news_kinds == PORT_COOP_NEWS_COUNT);

int port_coop_worn_by_another(int item, char *name, size_t size) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    const PeerId wearer = s.room ? wearer_of(s.room->wearers(), item) : 0;
    if (wearer == 0 || wearer == s.room->self())
        return 0;
    if (name != nullptr) {
        const std::string known = s.room->name_of(wearer);
        std::snprintf(name, size, "%s", known.empty() ? "?" : known.c_str());
    }
    return 1;
}

int port_coop_wearer_colour(int item, PortCoopColour *colour) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room || s.room->stage() != Stage::playing)
        return 0;
    const PeerId wearer = wearer_of(s.room->wearers(), item);
    *colour = colour_of(s, wearer != 0 ? wearer : s.room->self());
    return 1;
}

int port_coop_player_count(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return static_cast<int>(s.players.size());
}

int port_coop_player(int n, PortCoopPose *pose, uint64_t *peer) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    *peer = 0;
    if (n < 0 || static_cast<std::size_t>(n) >= s.players.size())
        return 0;
    *peer = s.players[n].peer;
    if (!s.players[n].here)
        return 0;
    const Pose &from = s.players[n].pose;
    *pose = {{from.map, {from.place[0], from.place[1], from.place[2]}, from.heading}, from.act, from.act_count, from.hurt, from.act_frame, from.look, from.health, from.fighting,
             {from.worn.weapon, from.worn.shield, from.worn.head, from.worn.body, from.worn.arms, from.worn.legs}, from.told_ms};
    return 1;
}

int port_coop_creature(uint8_t map, uint8_t spawn, uint16_t distance, PortCoopCreature *creature) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room || s.room->stage() != Stage::playing)
        return 0;
    const std::uint32_t now = now_ms();
    if (s.room->owners().owner(s.room->self(), map, spawn, distance, now) == 0)
        return 0;
    const Creature *seen = s.room->creature(map, spawn, now);
    if (seen == nullptr)
        return 0;
    *creature = {seen->spawn, seen->type, seen->motion, seen->motion_count, seen->hit_points, seen->distance,
                 {seen->place[0], seen->place[1], seen->place[2]}, seen->heading};
    return 1;
}

int port_coop_kept_read(uint32_t world, void *bytes, size_t size) {
    std::FILE *file = std::fopen(kept_path(world).string().c_str(), "rb");
    if (file == nullptr)
        return 0;
    const bool whole = std::fread(bytes, 1, size, file) == size && std::fgetc(file) == EOF;
    std::fclose(file);
    return whole;
}

// Whole or not at all: written beside it, then put in its place
void port_coop_kept_write(uint32_t world, const void *bytes, size_t size) {
    std::error_code error;
    std::filesystem::create_directories(folder(), error);
    const std::string path = kept_path(world).string(), made = path + ".tmp";
    std::FILE *file = std::fopen(made.c_str(), "wb");
    bool ok = file != nullptr && std::fwrite(bytes, 1, size, file) == size;
    if (file != nullptr)
        ok = std::fclose(file) == 0 && ok;
    if (ok)
        ok = port_replace_file(made.c_str(), path.c_str()) != 0;
    if (!ok)
        port_event("co-op: %s could not be written", path.c_str());
}
