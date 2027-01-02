// What is said to Discord's program, as text and bytes: no pipe, no thread, no game. Unit tested
// (tests/discord_test.cpp).
//
// A message is a frame: a 32-bit opcode and a 32-bit length, both little-endian, then that many bytes of JSON. The
// first is a handshake with the application's ID, answered by a frame with READY in it; every command is answered too.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace port::discord {

enum class Opcode : std::uint32_t { handshake = 0, frame = 1, close = 2, ping = 3, pong = 4 };

inline constexpr std::size_t kHeaderSize = 8;
inline constexpr std::size_t kMostPayload = 64 * 1024; // a longer one is not Discord's

struct Header {
    Opcode opcode;
    std::size_t length;
};

std::string frame(Opcode opcode, std::string_view json);
// nullopt: fewer than kHeaderSize bytes, an unknown opcode or a length past kMostPayload
std::optional<Header> read_header(std::string_view bytes);

// A co-op room
struct Party {
    std::string id;       // tells it from others; not its code
    int players = 1, most = 1;
    std::string join;     // what a friend who is let in is given: the room's code. Empty: nobody can join by this player

    bool operator==(const Party &other) const;
};

// What is played now
struct Played {
    bool in_game = false; // false: the title
    bool in_menu = false;
    std::string map;      // its name, "" when it has none
    int level = 0;
    int hp = 0, hp_max = 0, mp = 0, mp_max = 0;
    int to_next_level = 0;           // experience, 0 at the last level
    std::int64_t started_unix_s = 0; // when play began this session
    std::optional<Party> party;

    bool operator==(const Played &other) const;
    bool operator!=(const Played &other) const { return !(*this == other); }
};

std::string handshake_json(std::string_view application);
// SET_ACTIVITY for the process `pid`; `played` null takes the presence away
std::string activity_json(const Played *played, long pid, std::uint64_t nonce);

// What Discord tells of other people, once it is asked to (subscribe_json)
struct Join { std::string secret; };                // this player chose a friend's room there: that friend's Party::join
struct Asker { std::string user_id, name; };        // someone asks to join this player's
using Event = std::variant<Join, Asker>;
inline constexpr const char *kSubscriptions[] = {"ACTIVITY_JOIN", "ACTIVITY_JOIN_REQUEST"};
std::string subscribe_json(const char *event, std::uint64_t nonce);
// nullopt: another message, or one that is not as it should be. A name has no control characters and at most kMostName bytes
std::optional<Event> read_event(std::string_view json);
inline constexpr std::size_t kMostName = 32;
// Lets an Asker in: Discord gives them this player's Party::join
std::string invite_json(std::string_view user_id, std::uint64_t nonce);

} // namespace port::discord
