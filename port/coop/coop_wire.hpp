// The room's network: the Verdite online service (third_party/verdite-online), every connection through its relay, so
// that no player learns another's address. The game's thread; the library's own threads stay inside it.
#pragma once

#include "coop_room.hpp"

namespace port::coop {

struct WireRoom {
    std::string service;      // https://...
    std::string build;        // only players of the same build meet
    std::string code;         // room_code_valid
    std::string listed_as;    // listed_name(): this player hosts a public room, of a public code; empty: it does not
};

// 8 letters and digits. A public room's starts with P, and the service lists it; any other is found only by who was given it
bool room_code_valid(const std::string &code);
bool room_code_public(const std::string &code);
// New ones, from the system's random numbers
std::string new_private_code();
std::string new_public_code();

// Null, with why, when it cannot even be tried (no root certificates to know the service by)
std::unique_ptr<Wire> open_wire(const WireRoom &room, std::string &why);

// The public rooms of a build, as the service keeps them up to date while this is open
struct PublicRoom {
    std::string code, host;
    int players = 0, most = 0;
    std::optional<Listing> listing; // none: the service or the host gave none that can be read
};
class RoomList {
public:
    enum class State { loading, listing, failed };
    virtual ~RoomList() = default;
    virtual State state() const = 0;
    virtual std::vector<PublicRoom> rooms() = 0; // the newest first
};
std::unique_ptr<RoomList> open_room_list(const std::string &service, const std::string &build); // null: it cannot be tried

} // namespace port::coop
