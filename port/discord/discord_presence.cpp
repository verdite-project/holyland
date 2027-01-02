// What the game's side hands to Discord's thread (port/include/port/discord_presence.h). The setting is
// port_settings.discord_presence; the publisher is made on the game's thread, the first time there is something to show.
#include "port/discord_presence.h"

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "discord_publisher.hpp"
#include "port/coop.h"
#include "port/host.h"
#include "port/overlay.h"
#include "port/own_text.h"
#include "port/player_ui.h"
#include "port/settings.h"
#include "port/stats.h"
#include "port/teleport.h"

extern "C" {
#include "port/platform.h"
}

namespace {

using port::discord::Asker;
using port::discord::Join;
using port::discord::Party;
using port::discord::Played;
using port::discord::Publisher;

constexpr unsigned kVblanksASample = 60;
constexpr unsigned kNoticeMs = 8000;
constexpr auto kAskedFor = std::chrono::seconds(60); // who got no answer by then can ask again
constexpr std::size_t kMostAskers = 3; // a room's other places

std::string application() { return port_discord_application(); }

// The game's thread's own
struct Presence {
    std::unique_ptr<Publisher> publisher; // ends with the program
    bool shown = false;
    bool expecting = false; // --discord-join
    unsigned vblanks = 0;
    std::int64_t started_unix_s = 0;
};

Presence &presence() {
    static Presence instance;
    return instance;
}

// The menu's too
struct Waiting {
    Asker asker;
    std::chrono::steady_clock::time_point since;
};

struct Askers {
    std::mutex mutex;
    std::deque<Waiting> waiting; // the oldest first
    std::deque<std::string> let_in; // not told to Discord yet
};

Askers &askers() {
    static Askers instance;
    return instance;
}

std::optional<Party> party_now() {
    PortCoopParty room;
    if (!port_coop_party(&room))
        return std::nullopt;
    char id[24];
    std::snprintf(id, sizeof(id), "room-%016" PRIx64, room.room);
    return Party{id, room.players, room.most, room.open ? port_coop_code() : ""};
}

void join(const std::string &code) {
    if (!port_coop_code_valid(code.c_str())) {
        port_event("discord: an invite that is no room's code");
        return;
    }
    if (port_coop_state() != PORT_COOP_OFF) {
        if (code != port_coop_code())
            port_player_ui_notice(port_own_text(OWN_WORD("Leave this room to join another")), kNoticeMs);
        return;
    }
    port_event("discord: joining a friend's room");
    port_player_ui_close();
    port_coop_ask_join(code.c_str());
}

void hear_asker(Asker asker) {
    PortCoopParty room;
    if (!port_coop_party(&room) || !room.open)
        return;
    Askers &all = askers();
    const std::lock_guard lock(all.mutex);
    const bool known = std::any_of(all.waiting.begin(), all.waiting.end(), [&](const Waiting &each) { return each.asker.user_id == asker.user_id; });
    if (known || all.waiting.size() >= kMostAskers)
        return;
    char text[200];
    std::snprintf(text, sizeof(text), port_own_text(OWN_WORD("%s asked to join on Discord. See the Co-op menu.")), asker.name.c_str());
    port_player_ui_notice(text, kNoticeMs);
    all.waiting.push_back({std::move(asker), std::chrono::steady_clock::now()});
}

void hear_friends(Publisher &publisher) {
    for (port::discord::Event &event : publisher.take_events()) {
        if (const Join *chosen = std::get_if<Join>(&event))
            join(chosen->secret);
        else
            hear_asker(std::get<Asker>(std::move(event)));
    }
    PortCoopParty room;
    const bool open = port_coop_party(&room) && room.open;
    Askers &all = askers();
    const std::lock_guard lock(all.mutex);
    for (std::string &user_id : std::exchange(all.let_in, {}))
        if (open)
            publisher.invite(std::move(user_id));
    const auto now = std::chrono::steady_clock::now();
    while (!all.waiting.empty() && (!open || now - all.waiting.front().since >= kAskedFor))
        all.waiting.pop_front();
}

Played played_now(std::int64_t &started_unix_s) {
    Played played;
    PortStatsSnapshot stats;
    PortGameReadout game;

    if (port_stats_sample(&stats) == 0)
        return played;
    kf4_game_readout(&game);
    if (started_unix_s == 0)
        started_unix_s = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::system_clock::now().time_since_epoch()).count();
    played.in_game = true;
    played.in_menu = stats.in_menu != 0;
    played.map = game.map_loaded ? port_teleport_map_name(game.map_tag & 0xFF) : "";
    played.level = game.level;
    played.hp = game.hp;
    played.hp_max = game.hp_max;
    played.mp = game.mp;
    played.mp_max = game.mp_max;
    played.to_next_level = stats.level_to > stats.experience ? stats.level_to - stats.experience : 0;
    played.started_unix_s = started_unix_s;
    played.party = party_now();
    return played;
}

} // namespace

int port_discord_available(void) {
    static const bool available = !application().empty();
    return available;
}

int port_discord_on(void) {
    return port_discord_available() && port_settings.discord_presence;
}

void port_discord_set(int on) {
    port_settings.discord_presence = on != 0; // (port_discord_vblank sees it within a second)
}

void port_discord_expect_join(void) {
    presence().expecting = true;
}

int port_discord_asker(char *name, size_t size) {
    Askers &all = askers();
    const std::lock_guard lock(all.mutex);
    if (all.waiting.empty())
        return 0;
    std::snprintf(name, size, "%s", all.waiting.front().asker.name.c_str());
    return 1;
}

void port_discord_let_in(void) {
    Askers &all = askers();
    const std::lock_guard lock(all.mutex);
    if (all.waiting.empty())
        return;
    all.let_in.push_back(std::move(all.waiting.front().asker.user_id));
    all.waiting.pop_front();
}

void port_discord_vblank(void) {
    if (!port_discord_available() || (!port_settings.discord_presence && !presence().shown && !presence().expecting))
        return;
    Presence &p = presence();
    if (p.vblanks++ % kVblanksASample != 0)
        return;
    std::uint32_t mode = port_host_float_begin(); // (a new thread takes this one's rounding)
    if (p.publisher == nullptr)
        p.publisher = std::make_unique<Publisher>(application());
    if (p.expecting)
        p.publisher->listen();
    hear_friends(*p.publisher);
    if (port_settings.discord_presence)
        p.publisher->show(played_now(p.started_unix_s));
    else
        p.publisher->show(std::nullopt);
    p.shown = port_settings.discord_presence != 0;
    port_host_float_end(mode);
}
