// The room's network: the Verdite online service (third_party/verdite-online), every connection through its relay, so
// that no player learns another's address. The game's thread; the library's own threads stay inside it.
#pragma once

#include "coop_room.hpp"

namespace port::coop {

struct WireRoom {
    std::string service;      // https://...
    std::string build;        // only players of the same build meet
    std::string code;         // room_code_valid
};

// 8 letters and digits, not starting with P, which are the service's public rooms': this game's are never listed, and are
// found only by who was given the code
bool room_code_valid(const std::string &code);
// A new one, from the system's random numbers
std::string new_room_code();

// Null, with why, when it cannot even be tried (no root certificates to know the service by)
std::unique_ptr<Wire> open_wire(const WireRoom &room, std::string &why);

} // namespace port::coop
