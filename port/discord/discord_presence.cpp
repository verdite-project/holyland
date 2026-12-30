// What the game's side hands to Discord's thread (port/include/port/discord_presence.h). The setting is
// port_settings.discord_presence; the publisher is made on the game's thread, the first time there is something to show.
#include "port/discord_presence.h"

#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>

#include "discord_publisher.hpp"
#include "port/host.h"
#include "port/overlay.h"
#include "port/platform.h"
#include "port/settings.h"
#include "port/stats.h"
#include "port/teleport.h"

namespace {

using port::discord::Played;
using port::discord::Publisher;

constexpr unsigned kVblanksASample = 60;

std::string application() {
    const char *given = std::getenv("KF4_DISCORD_APP");
    return given != nullptr ? given : PORT_DISCORD_APPLICATION;
}

// The game's thread's own
struct Presence {
    std::unique_ptr<Publisher> publisher; // ends with the program
    bool shown = false;
    unsigned vblanks = 0;
    std::int64_t started_unix_s = 0;
};

Presence &presence() {
    static Presence instance;
    return instance;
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

void port_discord_vblank(void) {
    if (!port_discord_available() || (!port_settings.discord_presence && !presence().shown))
        return;
    Presence &p = presence();
    if (p.vblanks++ % kVblanksASample != 0)
        return;
    std::uint32_t mode = port_host_float_begin(); // (a new thread takes this one's rounding)
    if (p.publisher == nullptr)
        p.publisher = std::make_unique<Publisher>(application());
    if (port_settings.discord_presence)
        p.publisher->show(played_now(p.started_unix_s));
    else
        p.publisher->show(std::nullopt);
    p.shown = port_settings.discord_presence != 0;
    port_host_float_end(mode);
}
