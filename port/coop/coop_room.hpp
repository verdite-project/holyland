// One sitting in a co-op room: who is there, what each may say, and what of it reaches the game. It knows the network
// only as Wire (coop_wire.hpp has the real one, tests/coop_room_test.cpp one in memory) and the game only as the shared
// world's regions. The game's thread.
//
// The host is the room's first player; the world is its own. A guest says Hello, is sent the whole world and then a
// Welcome, and changes nothing of its game before that. Only the host's Welcome, Wipe and SentAway count, and only a
// welcomed guest's changes. Anything else is dropped and counted, never answered.
#pragma once

#include "coop_clock.hpp"
#include "coop_listing.hpp"
#include "coop_message.hpp"
#include "coop_owners.hpp"
#include "coop_wardrobe.hpp"
#include "coop_world.hpp"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace port::coop {

inline constexpr int others_most = 3;         // a room of four, less this player
inline constexpr int reliable_a_second = 200; // messages taken from one player, but for its poses, its creatures and the host's world

// How a room ended: lost is the connection alone, and the room may be there to go back to
enum class Ending { for_good, lost };

class Wire {
public:
    enum class Kind { joined, peer_open, peer_closed, packet, failed };
    struct Event {
        Kind kind = Kind::failed;
        PeerId peer = 0;               // joined: this machine's own
        PeerId first = 0;              // joined: the room's first player, 0: this one
        std::vector<std::uint8_t> bytes;
        std::string why;               // failed
        Ending ending = Ending::for_good; // failed
    };
    virtual ~Wire() = default;
    virtual std::optional<Event> poll() = 0;
    // reliable: arrives, and in order; else it may be lost
    virtual bool send(PeerId peer, bool reliable, std::span<const std::uint8_t> bytes) = 0;
    virtual void drop(PeerId peer) = 0;   // no more is heard of it
    virtual void remove(PeerId peer) = 0; // the host sends it out of the room, and it cannot come back
    virtual void describe(const Listing &listing) = 0; // the host's: a public room's row says so
};

struct ToldNews {
    News news;
    std::string by; // a player's name
};

struct ToldCast {
    Cast cast;
    PeerId by = 0;
};

enum class Stage {
    connecting,
    waiting,   // a guest, for the host's world
    arriving,  // the world is whole: the game is to be put there (arrival()), then arrived()
    playing,
    over,      // left, or lost: why()
};

struct Player {
    PeerId peer = 0;
    std::string name;
    bool here = false;  // it has said where it is lately
    bool heard = false; // or ever
    Pose pose;          // smoothed to now; not here: its last
};

// What a host knows of its guests by their installs, for the room that takes this one's place when its connection was lost
struct HostMemory {
    std::set<std::uint64_t> sent_away;
    std::map<std::uint64_t, std::size_t> seats; // where each sat first
    std::uint16_t wipes = 0;                    // Welcome's
};

class Room {
public:
    // `hosting`: whoever is in the room first otherwise is the host; a host that is not first gives up, as does a guest
    // that is. `self`: what this player says of itself (its install goes to the host alone)
    Room(std::unique_ptr<Wire> wire, Hello self, bool hosting, HostMemory memory = {});

    // Everything the network brought. The world's changes are put into the game only by a poll that `may_change_world`:
    // one from the main loop, not from under an open menu; the others keep them.
    void poll(std::uint32_t now_ms, bool may_change_world);
    // Whether a poll changed the world since the last call
    bool take_world_changed();
    Stage stage() const { return stage_; }
    const std::string &why() const { return why_; }
    Ending ending() const { return ending_; }
    const HostMemory &memory() const { return memory_; }
    bool hosting() const { return hosting_; }
    PeerId self() const { return self_; }
    PeerId host() const { return host_; } // 0: not in the room yet

    // The world's regions as the game has them; the host's before anyone is let in, a guest's before it arrives
    void share(std::vector<Region> regions);
    bool shared() const { return world_ != nullptr; }
    // The host, where a guest arrives: beside it, each frame
    void stand(const Welcome &where) { stand_ = where; }
    // A guest, arriving: where; then, once its game is there
    const Welcome &arrival() const { return arrival_; }
    void arrived();

    std::vector<Player> players(std::uint32_t now_ms) const;
    // The host: it is told to go, nothing it says is heard any more, and it is not let in to this room again: this game
    // knows it by its install, and the service by its address, which no player is told.
    bool send_away(PeerId peer);

    void tell(const Pose &pose);
    void tell(const Creatures &creatures);
    void tell(const Hit &hit);
    void tell(const Shot &shot);
    void tell(const News &news);
    void tell(const Cast &cast);
    // What this player has on, each time it may have changed. The host says who has a piece that two put on
    void wear(const Gear &gear);
    const std::vector<Wearer> &wearers() const { return hosting_ ? wardrobe_.wearers() : heard_wearers_; }
    std::optional<int> seat_of(PeerId peer) const; // below players_most; this player's too. None: not told yet
    std::string name_of(PeerId peer) const; // another player's; empty: not known yet
    void tell_world(); // what changed since
    void ask_save();
    void tell_saved(); // the host: its game was saved just now
    void tell_ended(); // the host, about to leave for good
    void set_rules(const Rules &rules); // the host: told when they are others
    const Rules &rules() const { return rules_; }
    // The host: everyone goes back to the last save. Its game then loads it, share()s again, and the guests are let in
    // anew by welcome_all().
    void wipe();
    void welcome_all();

    CreatureOwners &owners() { return owners_; }
    // What the machine that runs it last said of a creature; null: nothing lately
    const Creature *creature(std::uint8_t map, std::uint8_t spawn, std::uint32_t now_ms) const;
    std::optional<Hit> next_hit();
    std::optional<Shot> next_shot();
    // Another's spell or arrow, once its caster is shown where it cast it; one not asked for in time is dropped
    std::optional<ToldCast> next_cast(std::uint32_t now_ms);
    std::optional<ToldNews> next_news();
    bool take_save();  // the host: a guest stood at a save point
    bool take_saved(); // a guest: the host's game was saved
    bool take_wipe();  // a guest: back to the last save; its stage is waiting again
    std::uint32_t refused() const { return refused_; }

private:
    struct Heard { std::uint32_t at_ms = 0; Pose pose; };
    struct Other {
        std::string name;         // empty: it has not said Hello
        std::uint64_t install = 0;
        bool welcomed = false;    // the host: it has the world
        std::deque<Heard> poses;  // told one after the other, by its clock
        SenderClock clock;
        std::deque<Cast> casts;   // not shown yet
        std::uint16_t creatures_number = 0;
        bool creatures_heard = false;
        std::uint32_t budget_at_ms = 0;
        int budget = reliable_a_second; // what it may still send in this second
        std::uint32_t heard_ms = 0;     // anything
    };
    struct Seen { PeerId from = 0; std::uint32_t at_ms = 0; Creature creature; };

    void take(const Wire::Event &event, std::uint32_t now_ms);
    void take_packet(PeerId from, std::span<const std::uint8_t> bytes, std::uint32_t now_ms);
    bool take_message(PeerId from, Other &other, Message &message, std::uint32_t now_ms);
    bool take_pose(Other &other, const Pose &pose, std::uint32_t now_ms);
    bool take_creatures(PeerId from, Other &other, const Creatures &creatures, std::uint32_t now_ms);
    bool keep_world(PeerId from, const Other &other, World world);
    void put_world();
    void remove_sent_away();
    void tell_wearers();
    void seat(PeerId peer, std::uint64_t install); // the host: where it sat first, else any that is free, and everyone told
    void leave_seat(PeerId peer);
    void forget(PeerId peer); // gone, and what it had is free again
    void drop_ghosts(std::uint32_t now_ms);
    bool within_budget(Other &other, std::uint32_t now_ms);
    bool take_hello(PeerId from, Other &other, const Hello &hello);
    void welcome(PeerId peer, Other &other);
    void end(std::string why, Ending ending = Ending::for_good);
    bool send(PeerId peer, bool reliable, const Message &message);
    void send_all(bool reliable, const Message &message, PeerId but = 0);

    std::unique_ptr<Wire> wire_;
    Hello self_says_;
    std::string why_;
    Ending ending_ = Ending::for_good;
    bool hosting_;
    HostMemory memory_;
    Stage stage_ = Stage::connecting;
    PeerId self_ = 0, host_ = 0;
    std::map<PeerId, Other> others_;
    std::unique_ptr<SharedWorld> world_;
    Welcome stand_, arrival_;
    std::uint16_t pose_number_ = 0, creatures_number_ = 0;
    CreatureOwners owners_;
    std::map<std::pair<std::uint8_t, std::uint8_t>, Seen> seen_;
    std::deque<Hit> hits_;
    std::deque<Shot> shots_;
    std::deque<ToldNews> news_;
    Wardrobe wardrobe_;              // the host's; a guest's copy is heard_wearers_
    std::vector<Wearer> heard_wearers_;
    Seats seats_;                    // the host's, or as a guest heard them
    std::optional<Gear> told_gear_;  // as last told in this world
    struct Told { PeerId from; World world; }; // (no runs: Taken, which counts from its place among them on)
    std::deque<Told> waiting_world_;           // not in the game yet
    std::deque<std::vector<std::uint8_t>> untaken_; // a guest's own changes that the host has not taken yet
    std::size_t waiting_bytes_ = 0;
    bool world_changed_ = false;
    Rules rules_;
    struct Removal { PeerId peer; std::uint32_t at_ms; }; // sent away, and out of the room then if it has not left
    std::vector<Removal> removals_;
    std::uint32_t polled_ms_ = 0;
    bool save_asked_ = false, saved_ = false, wiped_ = false;
    std::uint32_t refused_ = 0;
};

} // namespace port::coop
