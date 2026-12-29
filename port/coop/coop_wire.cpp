// (coop_wire.hpp)
extern "C" {
#include "port/platform.h"
}
#include "coop_wire.hpp"

#include "port/root_certificates.hpp"

#include <random>
#include <string_view>
#include <verdite_online.h>

namespace port::coop {
namespace {

// No I, O, 0 or 1, which are taken for each other; the service's public codes are of these too
constexpr std::string_view letters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
constexpr std::size_t code_length = 8;

struct Close {
    void operator()(vo_session *session) const { vo_close(session); }
};

const char *words(vo_error error) {
    switch (error) {
    case VO_ERROR_UNREACHABLE: return "The co-op service cannot be reached.";
    case VO_ERROR_DISCONNECTED: return "The connection was lost.";
    case VO_ERROR_FULL: return "The room is full.";
    case VO_ERROR_BUILD_MISMATCH: return "The room is of another version of the game.";
    default: return "The co-op service refused.";
    }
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
                    return Event{Kind::failed, 0, 0, {}, words(event.error)};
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

private:
    std::unique_ptr<vo_session, Close> session_;
};

} // namespace

bool room_code_valid(const std::string &code) {
    return code.size() == code_length && code[0] != 'P' && code.find_first_not_of(letters) == std::string::npos;
}

std::string new_room_code() {
    std::random_device random; // (the system's, on every system this is built for)
    std::string code;
    while (code.size() < code_length) {
        const char letter = letters[random() % letters.size()];
        if (!code.empty() || letter != 'P')
            code += letter;
    }
    return code;
}

std::unique_ptr<Wire> open_wire(const WireRoom &room, std::string &why) {
    const std::string roots = root_certificates();
    if (roots.empty() && room.service.starts_with("https://")) {
        why = "This computer's certificates could not be read, so the co-op service cannot be trusted.";
        return nullptr;
    }
    const vo_config config{.service_url = room.service.c_str(), .game = "kf4", .build = room.build.c_str(), .room = room.code.c_str(),
                           .listed_as = nullptr, .root_certificates = roots.empty() ? nullptr : roots.c_str()};
    vo_session *session = vo_open(&config);
    if (session == nullptr) {
        why = "That is not a room's code: they are 8 letters and digits.";
        return nullptr;
    }
    return std::make_unique<ServiceWire>(session);
}

} // namespace port::coop
