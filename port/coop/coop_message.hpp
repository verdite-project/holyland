// What the machines of a co-op room say to each other: a version byte, a kind byte, the kind's fields. Everything that
// arrives is another person's bytes: decode() gives a message only when every field is in the range its comment names
// and no byte is missing or left over, so that nothing else has to doubt one. Pure; any thread.
//
// The host is the room's first player. Only it says Welcome, World and Wipe (coop_room.hpp takes them from no one else).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace port::coop {

inline constexpr std::size_t name_most = 16;         // bytes of UTF-8
inline constexpr std::size_t creatures_most = 32;    // in one Creatures
inline constexpr std::size_t world_bytes_most = 60000; // of one World's changes
inline constexpr int map_tags = 0x80;                // MapSlot.tag
inline constexpr int spawns_of_map = 0x80;           // Entity.spawn_index
inline constexpr float place_most = 1.0e6f;
inline constexpr float angle_most = 6.5f;

// PlayerState's numbers of what is worn (game/coop_body.h, CoopWorn): weapon 0-69; shield 0-29, head 30-54, body 55-79,
// arms 80-104, legs 105-129
struct Worn {
    std::uint8_t weapon = 0, shield = 0, head = 30, body = 55, arms = 80, legs = 105;
    bool operator==(const Worn &) const = default;
};
bool worn_valid(const Worn &worn);
// 1 to name_most bytes of whole UTF-8 characters, none a control character, not only spaces
bool name_valid(std::string_view name);

// Everyone to everyone, on opening
struct Hello {
    std::string name;
};
// The host to a guest, after its Hello: the world comes as World messages before it, and this is where to arrive
struct Welcome {
    std::uint32_t world = 0;         // the host's worlds' own number: a guest keeps a character for each
    std::uint8_t map = 0;            // below map_tags
    std::array<float, 3> place{};    // in the map's own coordinates
    float heading = 0;
};
// Part of the host's world (coop_world.hpp's runs), when a guest arrives and as it changes; a guest's own changes go to
// the host as one too
struct World {
    std::vector<std::uint8_t> runs;
};
// A player to everyone, many times a second (unreliable): where it is and what it does
struct Pose {
    std::uint16_t number = 0;        // counts up; an older one that comes late is dropped
    std::uint32_t told_ms = 0;       // by the clock of the machine that tells it; only differences mean anything
    std::uint8_t map = 0;
    std::array<float, 3> place{};
    float heading = 0;
    std::uint8_t act = 0;            // CoopAct, below acts
    std::uint8_t act_count = 0;
    std::uint8_t act_frame = 255;    // of its weapon's motion, 255: none to tell
    float look = 0;                  // radians up
    bool hurt = false;
    std::uint8_t health = 0;         // hundredths, to 100
    Worn worn;
};
inline constexpr std::uint8_t acts = 8; // COOP_ACT_COUNT
// A player to everyone (unreliable): the creatures its machine runs on a map, and how near its player is to each
struct Creature {
    std::uint8_t spawn = 0;          // below spawns_of_map
    std::uint8_t type = 0;           // EntitySpawnInfo.type_id: one of another type is not the same creature
    std::array<float, 3> place{};
    float heading = 0;
    std::uint8_t motion = 0;         // Motion_Start's number
    std::uint8_t motion_count = 0;   // changes when it starts again
    std::uint16_t hit_points = 0;
    std::uint16_t distance = 0;      // to the player whose machine this is
};
struct Creatures {
    std::uint16_t number = 0;
    std::uint8_t map = 0;
    std::vector<Creature> creatures; // to creatures_most
};
// A player to everyone: it hit a creature, for this much
struct Hit {
    std::uint8_t map = 0, spawn = 0, type = 0;
    std::uint16_t damage = 0;        // 1 to 9999
};
// The host to everyone: all were down, and the party goes back to the last save. The world and a Welcome come again
struct Wipe {};
// A guest to the host: it stood at a save point, so the world is to be saved
struct Save {};
// The host to a guest it no longer wants there
struct SentAway {};

// The host has put this guest's next World in the game, or refused it
struct Taken {};
using Message = std::variant<Hello, Welcome, World, Pose, Creatures, Hit, Wipe, Save, SentAway, Taken>;

std::vector<std::uint8_t> encode(const Message &message);
std::optional<Message> decode(std::span<const std::uint8_t> bytes);

} // namespace port::coop
