// (port/include/port/coop.h) One mutex keeps it all: the menu's calls are short and none waits on the network.
#include "port/coop.h"

#include "coop_room.hpp"
#include "coop_wire.hpp"
#include "port/file_replace.h"
#include "port/host.h"
#include "port/own_text.h"
#include "port/player_ui.h"
#include "port/settings.h"
#include "port/version.h"

extern "C" {
#include "port/platform.h"
}

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <random>

#if __has_include("build_rev.h")
#include "build_rev.h" // KF4_BUILD_REV (tools/build_rev.cmake)
#endif
#ifndef KF4_BUILD_REV
#define KF4_BUILD_REV "unknown"
#endif

namespace {

using namespace port::coop;

constexpr const char *kService = "https://verdite-online.voicedrew11.workers.dev";
constexpr unsigned kNoticeMs = 5000;

struct State {
    std::mutex mutex;
    std::unique_ptr<Room> room;
    PortCoopRequest request = PORT_COOP_NO_REQUEST;
    bool hosting = false;
    std::string code;
    std::vector<Player> players; // as of the last poll
    std::uint32_t refused = 0;   // told of in the log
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

// This install's number, which its guests keep their characters under
std::uint32_t own_world() {
    const auto path = folder() / "world.id";
    std::uint32_t id = 0;
    if (std::FILE *file = std::fopen(path.string().c_str(), "rb")) {
        if (std::fread(&id, sizeof(id), 1, file) != 1)
            id = 0;
        std::fclose(file);
    }
    if (id == 0) {
        std::random_device random;
        id = random() | 1u;
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        if (std::FILE *file = std::fopen(path.string().c_str(), "wb")) {
            if (std::fwrite(&id, sizeof(id), 1, file) != 1)
                port_event("co-op: %s cannot be written", path.string().c_str());
            std::fclose(file);
        }
    }
    return id;
}

std::filesystem::path character_path(std::uint32_t world) {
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
    if (why != nullptr)
        tell_player(port_own_text(why));
    s.room.reset();
    s.players.clear();
    s.code.clear();
    s.request = PORT_COOP_NO_REQUEST;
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

} // namespace

// ---- The player menu ------------------------------------------------------------------------------------------------

int port_coop_available(void) { return 1; }

PortCoopState port_coop_state(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return s.request == PORT_COOP_OPEN_ROOM ? PORT_COOP_STARTING : PORT_COOP_OFF;
    return s.room->stage() == Stage::playing ? PORT_COOP_IN_ROOM : PORT_COOP_STARTING;
}

int port_coop_hosting(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return s.hosting && (s.room || s.request == PORT_COOP_OPEN_ROOM);
}

void port_coop_ask_host(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        return;
    const char *test = environment("KF4_COOP_HOST");
    s.hosting = true;
    s.code = test != nullptr && room_code_valid(test) ? test : new_room_code();
    s.request = PORT_COOP_OPEN_ROOM;
}

void port_coop_ask_join(const char *code) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    const std::string tidy = tidy_code(code);
    if (s.room || !room_code_valid(tidy))
        return;
    s.hosting = false;
    s.code = tidy;
    s.request = PORT_COOP_OPEN_ROOM;
}

void port_coop_ask_leave(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.request = PORT_COOP_LEAVE_ROOM;
    else
        close(s, nullptr);
}

int port_coop_code_valid(const char *code) { return room_code_valid(tidy_code(code)); }

const char *port_coop_code(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return kept_text(s.code);
}

const char *port_coop_status(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (!s.room)
        return port_own_text(s.request == PORT_COOP_OPEN_ROOM ? OWN_WORD("Starts when you are in play and this menu is closed.") : "");
    switch (s.room->stage()) {
    case Stage::connecting: return port_own_text(OWN_WORD("Connecting..."));
    case Stage::waiting:
    case Stage::arriving: return port_own_text(OWN_WORD("Joining the host's world..."));
    case Stage::playing: return port_own_text(s.players.empty() ? OWN_WORD("Waiting for others to join.") : OWN_WORD("In a room."));
    case Stage::over: break;
    }
    return "";
}

int port_coop_player_name(int n, char *name, size_t size) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (n < 0 || static_cast<std::size_t>(n) >= s.players.size())
        return 0;
    std::snprintf(name, size, "%s", s.players[n].name.c_str());
    return 1;
}

void port_coop_ask_send_away(int n) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room && n >= 0 && static_cast<std::size_t>(n) < s.players.size())
        s.room->send_away(s.players[n].peer);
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
    const char *service = environment("KF4_COOP_SERVICE");
    std::string why;
    auto wire = open_wire({service != nullptr ? service : kService, build(), s.code}, why);
    s.request = PORT_COOP_NO_REQUEST;
    if (!wire) {
        close(s, why.c_str());
        return;
    }
    s.refused = 0;
    s.room = std::make_unique<Room>(std::move(wire), player_name(), s.hosting);
}

void port_coop_close(const char *why) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room && why == nullptr && s.room->stage() == Stage::over)
        why = s.room->why().c_str();
    const std::string kept = why != nullptr ? why : "";
    close(s, kept.empty() ? nullptr : kept.c_str());
}

PortCoopStage port_coop_stage(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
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
    if (!s.room)
        return 0;
    const std::uint32_t now = now_ms();
    s.room->poll(now, may_change_world != 0);
    if (s.room->stage() != Stage::over)
        note_players(s, s.room->players(now));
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
              static_cast<int>(RegionKind::purse) == PORT_COOP_PURSE && static_cast<int>(RegionKind::dropped_items) == PORT_COOP_DROPPED_ITEMS &&
              static_cast<int>(RegionKind::trigger_items) == PORT_COOP_TRIGGER_ITEMS);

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

void port_coop_arrived(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (s.room)
        s.room->arrived();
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

int port_coop_take_save(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return s.room && s.room->take_save();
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

int port_coop_player_count(void) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    return static_cast<int>(s.players.size());
}

int port_coop_player(int n, PortCoopPose *pose, uint64_t *peer) {
    State &s = state();
    const std::lock_guard lock(s.mutex);
    if (n < 0 || static_cast<std::size_t>(n) >= s.players.size() || !s.players[n].here)
        return 0;
    const Pose &from = s.players[n].pose;
    *pose = {{from.map, {from.place[0], from.place[1], from.place[2]}, from.heading}, from.act, from.act_count, from.hurt, from.act_frame, from.look, from.health,
             {from.worn.weapon, from.worn.shield, from.worn.head, from.worn.body, from.worn.arms, from.worn.legs}, from.told_ms};
    *peer = s.players[n].peer;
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

int port_coop_character_read(uint32_t world, void *bytes, size_t size) {
    std::FILE *file = std::fopen(character_path(world).string().c_str(), "rb");
    if (file == nullptr)
        return 0;
    const bool whole = std::fread(bytes, 1, size, file) == size && std::fgetc(file) == EOF;
    std::fclose(file);
    return whole;
}

// Whole or not at all: written beside it, then put in its place
void port_coop_character_write(uint32_t world, const void *bytes, size_t size) {
    std::error_code error;
    std::filesystem::create_directories(folder(), error);
    const std::string path = character_path(world).string(), made = path + ".tmp";
    std::FILE *file = std::fopen(made.c_str(), "wb");
    bool ok = file != nullptr && std::fwrite(bytes, 1, size, file) == size;
    if (file != nullptr)
        ok = std::fclose(file) == 0 && ok;
    if (ok)
        ok = port_replace_file(made.c_str(), path.c_str()) != 0;
    if (!ok)
        port_event("co-op: the character could not be kept in %s", path.c_str());
}
