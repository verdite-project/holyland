// (coop_wire.hpp)
extern "C" {
#include "port/platform.h"
}
#include "coop_wire.hpp"

#include "port/root_certificates.hpp"

#include <array>
#include <random>
#include <span>
#include <string_view>
#include <verdite_online.h>

namespace port::coop {
namespace {

// No I, O, 0 or 1, which are taken for each other; the service's public codes are of these too
constexpr std::string_view letters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
constexpr const char *game_name = "kf4";
constexpr std::size_t code_length = 8;
constexpr char public_letter = 'P'; // the service lists no other room

struct Close {
    void operator()(vo_session *session) const { vo_close(session); }
};

const char *words(vo_error error) {
    switch (error) {
    case VO_ERROR_UNREACHABLE: return "The co-op service cannot be reached.";
    case VO_ERROR_DISCONNECTED: return "The connection was lost.";
    case VO_ERROR_FULL: return "The room is full.";
    case VO_ERROR_BUILD_MISMATCH: return "The room is of another version of the game.";
    case VO_ERROR_REMOVED: return "The host sent you out of the room.";
    default: return "The co-op service refused.";
    }
}

// What another try cannot mend
Ending ending_of(vo_error error) {
    return error == VO_ERROR_BUILD_MISMATCH || error == VO_ERROR_REMOVED || error == VO_ERROR_PROTOCOL ? Ending::for_good : Ending::lost;
}

class ServiceWire : public Wire {
public:
    explicit ServiceWire(vo_session *session) : session_(session) {}

    std::optional<Event> poll() override {
        vo_event event;
        while (vo_poll(session_.get(), &event)) {
            switch (event.kind) {
            case VO_EVENT_JOINED: return Event{Kind::joined, event.peer, event.first, {}, {}};
            case VO_EVENT_PEER_OPEN: return Event{Kind::peer_open, event.peer, 0, {}, {}};
            case VO_EVENT_PEER_CLOSED: return Event{Kind::peer_closed, event.peer, 0, {}, {}};
            case VO_EVENT_PACKET: return Event{Kind::packet, event.peer, 0, {event.data, event.data + event.size}, {}};
            case VO_EVENT_ERROR:
                if (event.error != VO_ERROR_PEER_FAILED) // (that one is closed too, and said so)
                {
                    port_event("co-op: the service's connection ended: %s", event.message != nullptr ? event.message : "");
                    return Event{Kind::failed, 0, 0, {}, words(event.error), ending_of(event.error)};
                }
                break;
            }
        }
        return std::nullopt;
    }
    bool send(PeerId peer, bool reliable, std::span<const std::uint8_t> bytes) override {
        return vo_send(session_.get(), peer, reliable ? VO_CHANNEL_CONTROL : VO_CHANNEL_STATE, bytes.data(), bytes.size()) != 0;
    }
    void drop(PeerId peer) override { vo_drop(session_.get(), peer); }
    void remove(PeerId peer) override { vo_remove(session_.get(), peer); }
    void describe(const Listing &listing) override { vo_describe(session_.get(), listing.map, listing_note(listing).c_str()); }

private:
    std::unique_ptr<vo_session, Close> session_;
};

class ServiceRoomList : public RoomList {
public:
    explicit ServiceRoomList(vo_lobby *lobby) : lobby_(lobby) {}

    State state() const override {
        switch (vo_lobby_state_of(lobby_.get())) {
        case VO_LOBBY_CONNECTING: return State::loading;
        case VO_LOBBY_LISTING: return State::listing;
        case VO_LOBBY_FAILED: break;
        }
        return State::failed;
    }
    std::vector<PublicRoom> rooms() override {
        std::array<vo_listed_room, listed_most> rows;
        int changed = 0;
        const std::size_t count = vo_lobby_rooms(lobby_.get(), rows.data(), rows.size(), &changed);
        std::vector<PublicRoom> rooms;
        for (const vo_listed_room &row : std::span(rows).first(count))
            if (room_code_public(row.room))
                rooms.push_back({row.room, row.host, static_cast<int>(row.players), static_cast<int>(row.most), read_listing_note(row.note)});
        return rooms;
    }

private:
    static constexpr std::size_t listed_most = 50; // the service's
    struct CloseLobby {
        void operator()(vo_lobby *lobby) const { vo_lobby_close(lobby); }
    };
    std::unique_ptr<vo_lobby, CloseLobby> lobby_;
};

std::string random_letters(std::size_t count) {
    std::random_device random; // (the system's, on every system this is built for)
    std::string text;
    while (text.size() < count)
        text += letters[random() % letters.size()];
    return text;
}

} // namespace

bool room_code_valid(const std::string &code) {
    return code.size() == code_length && code.find_first_not_of(letters) == std::string::npos;
}

bool room_code_public(const std::string &code) { return room_code_valid(code) && code[0] == public_letter; }

std::string new_private_code() {
    std::string code;
    do
        code = random_letters(code_length);
    while (code[0] == public_letter);
    return code;
}

std::string new_public_code() { return public_letter + random_letters(code_length - 1); }

std::unique_ptr<Wire> open_wire(const WireRoom &room, std::string &why) {
    const std::string roots = root_certificates();
    if (roots.empty() && room.service.starts_with("https://")) {
        why = "This computer's certificates could not be read, so the co-op service cannot be trusted.";
        return nullptr;
    }
    const vo_config config{.service_url = room.service.c_str(), .game = game_name, .build = room.build.c_str(), .room = room.code.c_str(),
                           .listed_as = room.listed_as.empty() ? nullptr : room.listed_as.c_str(), .root_certificates = roots.empty() ? nullptr : roots.c_str()};
    vo_session *session = vo_open(&config);
    if (session == nullptr) {
        why = "That is not a room's code: they are 8 letters and digits.";
        return nullptr;
    }
    return std::make_unique<ServiceWire>(session);
}

std::unique_ptr<RoomList> open_room_list(const std::string &service, const std::string &build) {
    const std::string roots = root_certificates();
    vo_lobby *lobby = vo_lobby_open(service.c_str(), game_name, build.c_str(), roots.empty() ? nullptr : roots.c_str());
    return lobby != nullptr ? std::make_unique<ServiceRoomList>(lobby) : nullptr;
}

} // namespace port::coop
