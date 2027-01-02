// (coop_room.hpp)
#include "coop_room.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace port::coop {
namespace {

constexpr std::uint32_t shown_late_ms = 100;   // others are shown this far back, between two poses they sent
constexpr std::uint32_t gone_after_ms = 3000;  // no pose for this long: not shown
constexpr std::uint32_t creature_ms = CreatureOwners::silence_ms;
constexpr std::size_t poses_kept = 32;
constexpr std::size_t hits_kept = 256;
constexpr std::size_t shots_kept = 32, news_kept = 256;          // (the game takes them each frame; effects have few slots)
constexpr std::size_t casts_kept = 32;                                 // from each player
constexpr std::uint32_t cast_late_ms = 1000;   // seen so long after it was cast, a spell is none any more
constexpr std::size_t waiting_world_most = 2 * 1024 * 1024;
constexpr std::size_t waiting_messages_most = 20000;
constexpr std::size_t untaken_most = 4000; // (8 minutes of them: the host is in a menu, or gone)
constexpr std::size_t seats_remembered = 64;     // (a game may give a new install each time it comes)
constexpr std::uint32_t removal_after_ms = 1000; // one sent away hears so first
constexpr float same_step = 600.0f;            // further between two poses is no step: it is put there
constexpr float pi = 3.14159265f;

bool newer(std::uint16_t number, std::uint16_t than) {
    return static_cast<std::int16_t>(number - than) > 0;
}

float turned(float from, float to, float part) {
    float way = std::remainder(to - from, 2.0f * pi);
    return std::remainder(from + way * part, 2.0f * pi);
}

float apart(const Pose &a, const Pose &b) {
    return std::hypot(a.place[0] - b.place[0], a.place[1] - b.place[1], a.place[2] - b.place[2]);
}

Pose between(const Pose &a, const Pose &b, float part) {
    if (a.map != b.map || apart(a, b) > same_step)
        return part < 0.5f ? a : b;
    Pose pose = part < 0.5f ? a : b;
    for (int axis = 0; axis < 3; ++axis)
        pose.place[axis] = a.place[axis] + (b.place[axis] - a.place[axis]) * part;
    pose.heading = turned(a.heading, b.heading, part);
    pose.look = a.look + (b.look - a.look) * part;
    return pose;
}

} // namespace

Room::Room(std::unique_ptr<Wire> wire, Hello self, bool hosting, HostMemory memory)
    : wire_(std::move(wire)), self_says_(std::move(self)), hosting_(hosting), memory_(std::move(memory)) {}

void Room::end(std::string why, Ending ending) {
    if (stage_ == Stage::over)
        return;
    stage_ = Stage::over;
    why_ = std::move(why);
    ending_ = ending;
    others_.clear();
    owners_.clear();
    seen_.clear();
}

bool Room::send(PeerId peer, bool reliable, const Message &message) {
    return wire_->send(peer, reliable, encode(message));
}

void Room::send_all(bool reliable, const Message &message, PeerId but) {
    if (stage_ != Stage::playing)
        return;
    const auto bytes = encode(message);
    std::vector<PeerId> peers;
    for (const auto &[peer, other] : others_)
        if (peer != but && !other.name.empty() && (!hosting_ || other.welcomed))
            peers.push_back(peer);
    for (const PeerId peer : peers)
        wire_->send(peer, reliable, bytes);
}

void Room::poll(std::uint32_t now_ms, bool may_change_world) {
    while (stage_ != Stage::over) {
        const auto event = wire_->poll();
        if (!event)
            break;
        take(*event, now_ms);
    }
    polled_ms_ = now_ms;
    if (hosting_ && stage_ == Stage::playing) {
        remove_sent_away();
        drop_ghosts(now_ms);
        wire_->describe({stand_.map, rules_});
    }
    if (may_change_world && stage_ == Stage::playing)
        put_world();
}

void Room::remove_sent_away() {
    std::erase_if(removals_, [&](const Removal &each) {
        const bool due = static_cast<std::int32_t>(polled_ms_ - each.at_ms) >= 0;
        if (due)
            wire_->remove(each.peer);
        return due;
    });
}

void Room::take(const Wire::Event &event, std::uint32_t now_ms) {
    switch (event.kind) {
    case Wire::Kind::joined:
        self_ = event.peer;
        host_ = event.first == 0 ? event.peer : event.first;
        if (hosting_ != (event.first == 0))
            end(hosting_ ? "That room code is taken. Try again." : "No room has that code now.", Ending::lost);
        else
            stage_ = hosting_ ? Stage::playing : Stage::waiting;
        if (hosting_)
            seat(self_, 0);
        break;
    case Wire::Kind::peer_open:
        if (others_.size() >= others_most || event.peer == 0 || event.peer == self_) {
            wire_->drop(event.peer);
            break;
        }
        others_[event.peer].heard_ms = now_ms;
        send(event.peer, true, Hello{self_says_.name, event.peer == host_ ? self_says_.install : 0});
        break;
    case Wire::Kind::peer_closed:
        std::erase_if(removals_, [&](const Removal &each) { return each.peer == event.peer; });
        forget(event.peer);
        if (event.peer == host_)
            end("The host has left.", Ending::lost); // (one that means to says so: Ended)
        break;
    case Wire::Kind::packet: take_packet(event.peer, event.bytes, now_ms); break;
    case Wire::Kind::failed: end(event.why, event.ending); break;
    }
}

void Room::forget(PeerId peer) {
    others_.erase(peer);
    owners_.left(peer);
    wardrobe_.left(peer); // (what it had on is the party's, and free again)
    tell_wearers();
    leave_seat(peer);
    std::erase_if(seen_, [&](const auto &each) { return each.second.from == peer; });
}

// One whose connection broke comes back before the service has given it up: the one it was, silent since, goes, and its seat
// is the same player's again. Two that are both heard are two players, whatever they say they are
void Room::drop_ghosts(std::uint32_t now_ms) {
    for (const auto &[ghost, was] : others_) {
        if (was.install == 0 || now_ms - was.heard_ms < gone_after_ms)
            continue;
        const auto back = std::ranges::find_if(others_, [&](const auto &each) {
            return each.first != ghost && each.second.install == was.install && now_ms - each.second.heard_ms < gone_after_ms;
        });
        if (back == others_.end())
            continue;
        const PeerId gone = ghost, same = back->first;
        const std::uint64_t install = was.install;
        forget(gone);
        wire_->drop(gone);
        leave_seat(same);
        seat(same, install);
        return; // (the next poll looks for another)
    }
}

bool Room::within_budget(Other &other, std::uint32_t now_ms) {
    if (now_ms - other.budget_at_ms >= 1000) {
        other.budget_at_ms = now_ms;
        other.budget = reliable_a_second;
    }
    return other.budget-- > 0;
}

void Room::take_packet(PeerId from, std::span<const std::uint8_t> bytes, std::uint32_t now_ms) {
    const auto other = others_.find(from);
    if (other == others_.end())
        return;
    other->second.heard_ms = now_ms;
    auto message = decode(bytes);
    if (!message || !take_message(from, other->second, *message, now_ms))
        ++refused_;
}

// Whether it was taken
bool Room::take_message(PeerId from, Other &other, Message &message, std::uint32_t now_ms) {
    if (const auto *pose = std::get_if<Pose>(&message))
        return take_pose(other, *pose, now_ms);
    if (const auto *creatures = std::get_if<Creatures>(&message))
        return take_creatures(from, other, *creatures, now_ms);
    const bool from_host = from == host_;
    if (auto *world = std::get_if<World>(&message))
        return (from_host || within_budget(other, now_ms)) && keep_world(from, other, std::move(*world));
    if (!within_budget(other, now_ms))
        return false;
    if (const auto *hello = std::get_if<Hello>(&message))
        return take_hello(from, other, *hello);
    if (const auto *arrival = std::get_if<Welcome>(&message)) {
        if (!from_host || stage_ != Stage::waiting)
            return false;
        arrival_ = *arrival;
        stage_ = Stage::arriving;
        return true;
    }
    if (const auto *hit = std::get_if<Hit>(&message)) {
        if (stage_ != Stage::playing || other.name.empty() || hits_.size() >= hits_kept)
            return false;
        hits_.push_back(*hit);
        return true;
    }
    if (const auto *shot = std::get_if<Shot>(&message)) {
        if (stage_ != Stage::playing || other.name.empty())
            return false;
        if (shots_.size() < shots_kept) // (a player in a menu takes none: that is no one's fault)
            shots_.push_back(*shot);
        return true;
    }
    if (const auto *cast = std::get_if<Cast>(&message)) {
        if (stage_ != Stage::playing || other.name.empty())
            return false;
        if (other.casts.size() >= casts_kept) // (nor is this)
            other.casts.pop_front();
        other.casts.push_back(*cast);
        return true;
    }
    if (const auto *news = std::get_if<News>(&message)) {
        if (other.name.empty() || (hosting_ ? !other.welcomed : stage_ != Stage::playing && stage_ != Stage::arriving) || news_.size() >= news_kept)
            return false;
        news_.push_back({*news, other.name});
        return true;
    }
    if (const auto *wear = std::get_if<Wear>(&message)) {
        if (!hosting_ || !other.welcomed)
            return false;
        wardrobe_.wants(from, wear->gear);
        tell_wearers();
        return true;
    }
    if (std::holds_alternative<Save>(message)) {
        if (!hosting_ || !other.welcomed)
            return false;
        save_asked_ = true;
        return true;
    }
    if (!from_host)
        return false;
    if (std::holds_alternative<Taken>(message))
        return stage_ == Stage::playing && keep_world(from, other, World{});
    if (std::holds_alternative<Saved>(message)) {
        if (stage_ == Stage::playing) // (one still arriving has nothing of its own to go back to yet)
            saved_ = true;
        return true;
    }
    if (const auto *rules = std::get_if<Rules>(&message)) {
        rules_ = *rules;
        return true;
    }
    if (const auto *wearers = std::get_if<Wearers>(&message)) {
        heard_wearers_ = wearers->wearers;
        return true;
    }
    if (const auto *seats = std::get_if<Seats>(&message)) {
        seats_ = *seats;
        return true;
    }
    if (std::holds_alternative<Wipe>(message)) {
        if (stage_ != Stage::playing && stage_ != Stage::arriving)
            return false;
        wiped_ = true;
        news_.clear(); // (the last save is from before it)
        told_gear_.reset();
        untaken_.clear();
        stage_ = Stage::waiting;
        world_.reset();
        waiting_world_.clear();
        waiting_bytes_ = 0;
    } else if (std::holds_alternative<Ended>(message)) {
        end("The host has left.");
    } else {
        end("The host sent you out of the room.");
    }
    return true;
}

// `other` is gone from the room when it was sent away before
bool Room::take_hello(PeerId from, Other &other, const Hello &hello) {
    if (!other.name.empty())
        return false; // (a name is said once)
    if (hosting_ && memory_.sent_away.contains(hello.install)) {
        send_away(from);
        return true;
    }
    other.name = hello.name;
    other.install = hello.install;
    if (hosting_) {
        seat(from, hello.install);
        welcome(from, other);
    }
    return true;
}

bool Room::take_pose(Other &other, const Pose &pose, std::uint32_t now_ms) {
    if (other.name.empty() || (hosting_ && !other.welcomed))
        return false;
    if (!other.poses.empty() && !newer(pose.number, other.poses.back().pose.number))
        return true; // (late, not wrong)
    const bool same_clock = other.clock.heard(pose.told_ms, now_ms);
    if (!same_clock || (!other.poses.empty() && static_cast<std::int32_t>(pose.told_ms - other.poses.back().pose.told_ms) <= 0))
        other.poses.clear(); // (never two at one time: between() divides by what lies between them)
    other.poses.push_back({now_ms, pose});
    if (other.poses.size() > poses_kept)
        other.poses.pop_front();
    return true;
}

bool Room::take_creatures(PeerId from, Other &other, const Creatures &creatures, std::uint32_t now_ms) {
    if (other.name.empty() || (hosting_ && !other.welcomed))
        return false;
    if (other.creatures_heard && !newer(creatures.number, other.creatures_number))
        return true;
    other.creatures_heard = true;
    other.creatures_number = creatures.number;
    for (const Creature &each : creatures.creatures) {
        owners_.heard(from, creatures.map, each.spawn, each.distance, now_ms);
        Seen &seen = seen_[{creatures.map, each.spawn}]; // (at most every spawn of every map)
        if (seen.from == from || seen.from == 0 || now_ms - seen.at_ms > creature_ms || each.distance <= seen.creature.distance)
            seen = {from, now_ms, each};
    }
    return true;
}

bool Room::keep_world(PeerId from, const Other &other, World world) {
    if (hosting_ ? !other.welcomed : from != host_)
        return false;
    if (waiting_bytes_ + world.runs.size() > waiting_world_most || waiting_world_.size() >= waiting_messages_most) {
        if (!hosting_)
            end("The connection is too slow to keep up with the host.");
        return false;
    }
    waiting_bytes_ += world.runs.size();
    waiting_world_.push_back({from, std::move(world)});
    return true;
}

// The host passes a guest's changes on, so that all of them come to everyone in one order
void Room::put_world() {
    while (world_ && !waiting_world_.empty()) {
        const Told told = std::move(waiting_world_.front());
        waiting_world_.pop_front();
        waiting_bytes_ -= told.world.runs.size();
        if (told.world.runs.empty()) {
            if (!untaken_.empty())
                untaken_.pop_front();
            continue;
        }
        const bool accepted = world_->accept(told.world.runs, untaken_);
        if (hosting_)
            send(told.from, true, Taken{});
        if (!accepted) {
            ++refused_;
            continue;
        }
        world_changed_ = true;
        if (!hosting_)
            continue;
        if (auto others = world_->passed_on(told.world.runs); !others.empty())
            send_all(true, World{std::move(others)}, told.from);
    }
}

void Room::welcome(PeerId peer, Other &other) {
    if (!world_)
        return; // (it is between two loads: welcome_all)
    tell_world(); // (what is not told yet goes to the others first, then the whole of it to this one)
    for (auto &runs : world_->everything(world_bytes_most))
        send(peer, true, World{std::move(runs)});
    send(peer, true, rules_);
    send(peer, true, Wearers{wardrobe_.wearers()});
    send(peer, true, seats_);
    Welcome arrival = stand_;
    arrival.wipes = memory_.wipes;
    send(peer, true, arrival);
    other.welcomed = true;
}

void Room::share(std::vector<Region> regions) {
    world_ = std::make_unique<SharedWorld>(hosting_ ? Side::host : Side::guest, std::move(regions));
    const std::uint32_t refused_before = refused_;
    if (!hosting_)
        put_world();
    if (refused_ != refused_before)
        end("The host's world could not be read.");
}

void Room::arrived() {
    if (stage_ == Stage::arriving)
        stage_ = Stage::playing;
}

std::vector<Player> Room::players(std::uint32_t now_ms) const {
    std::vector<Player> players;
    for (const auto &[peer, other] : others_) {
        if (other.name.empty())
            continue;
        Player player{peer, other.name, false, !other.poses.empty(), {}};
        if (player.heard)
            player.pose = other.poses.back().pose;
        if (!other.poses.empty() && now_ms - other.poses.back().at_ms < gone_after_ms) {
            const std::uint32_t shown = other.clock.at(now_ms) - shown_late_ms;
            std::size_t i = other.poses.size() - 1;
            while (i > 0 && static_cast<std::int32_t>(shown - other.poses[i].pose.told_ms) < 0)
                --i;
            const Heard &a = other.poses[i], &b = other.poses[std::min(i + 1, other.poses.size() - 1)];
            const float length = static_cast<float>(b.pose.told_ms - a.pose.told_ms);
            const float part = length > 0 ? std::clamp(static_cast<float>(static_cast<std::int32_t>(shown - a.pose.told_ms)) / length, 0.0f, 1.0f) : 0.0f;
            player.here = true;
            player.pose = between(a.pose, b.pose, part);
        }
        players.push_back(std::move(player));
    }
    return players;
}

bool Room::send_away(PeerId peer) {
    const auto other = others_.find(peer);
    if (!hosting_ || other == others_.end())
        return false;
    if (other->second.install != 0)
        memory_.sent_away.insert(other->second.install);
    send(peer, true, SentAway{});
    removals_.push_back({peer, polled_ms_ + removal_after_ms});
    forget(peer);
    return true; // (what it still sends is of no one here; its own game leaves when it hears)
}

void Room::tell(const Pose &pose) {
    Pose numbered = pose;
    numbered.number = ++pose_number_;
    send_all(false, numbered);
}

void Room::tell(const Creatures &creatures) {
    if (creatures.creatures.empty())
        return;
    Creatures numbered = creatures;
    numbered.number = ++creatures_number_;
    send_all(false, numbered);
}

void Room::tell(const Hit &hit) { send_all(true, hit); }
void Room::tell(const Shot &shot) { send_all(true, shot); }
void Room::tell(const News &news) { send_all(true, news); }
void Room::tell(const Cast &cast) { send_all(true, cast); }

void Room::wear(const Gear &gear) {
    if (stage_ != Stage::playing || told_gear_ == gear)
        return;
    told_gear_ = gear;
    if (!hosting_) {
        send(host_, true, Wear{gear});
        return;
    }
    wardrobe_.wants(self_, gear);
    tell_wearers();
}

void Room::tell_wearers() {
    if (hosting_)
        send_all(true, Wearers{wardrobe_.wearers()});
}

void Room::seat(PeerId peer, std::uint64_t install) {
    const auto last = install != 0 ? memory_.seats.find(install) : memory_.seats.end();
    const auto free = last != memory_.seats.end() && seats_.peers[last->second] == 0 ? seats_.peers.begin() + last->second
                                                                                     : std::ranges::find(seats_.peers, PeerId{0});
    if (free == seats_.peers.end())
        return; // (a ghost has it: drop_ghosts)
    *free = peer;
    // (one that has a seat already keeps it in mind: a ghost may be in it)
    if (install != 0 && last == memory_.seats.end() && memory_.seats.size() < seats_remembered)
        memory_.seats[install] = static_cast<std::size_t>(free - seats_.peers.begin());
    send_all(true, seats_);
}

void Room::leave_seat(PeerId peer) {
    if (!hosting_)
        return; // (the host says so)
    std::ranges::replace(seats_.peers, peer, PeerId{0});
    send_all(true, seats_);
}

std::optional<int> Room::seat_of(PeerId peer) const {
    const auto at = std::ranges::find(seats_.peers, peer);
    if (peer == 0 || at == seats_.peers.end())
        return std::nullopt;
    return static_cast<int>(at - seats_.peers.begin());
}

std::string Room::name_of(PeerId peer) const {
    const auto other = others_.find(peer);
    return other != others_.end() ? other->second.name : "";
}

void Room::tell_world() {
    if (stage_ != Stage::playing || !world_)
        return;
    auto runs = world_->changes(world_bytes_most);
    if (runs.empty())
        return;
    if (hosting_) {
        send_all(true, World{std::move(runs)});
        return;
    }
    untaken_.push_back(runs);
    if (untaken_.size() > untaken_most)
        end("The connection is too slow to keep up with the host.");
    else
        send(host_, true, World{std::move(runs)});
}

void Room::ask_save() {
    if (!hosting_ && stage_ == Stage::playing)
        send(host_, true, Save{});
}

void Room::tell_saved() {
    if (hosting_)
        send_all(true, Saved{});
}

void Room::tell_ended() {
    if (hosting_)
        send_all(true, Ended{});
}

void Room::set_rules(const Rules &rules) {
    if (!hosting_ || rules == rules_)
        return;
    rules_ = rules;
    send_all(true, rules_);
}

void Room::wipe() {
    if (!hosting_)
        return;
    ++memory_.wipes;
    send_all(true, Wipe{});
    world_.reset();
    waiting_world_.clear();
    waiting_bytes_ = 0;
    hits_.clear();
    shots_.clear();
    news_.clear();
    wardrobe_.clear(); // (the host has what it wore at the last save; the guests put on what is free then)
    told_gear_.reset();
    for (auto &[peer, other] : others_) {
        other.welcomed = false;
        other.casts.clear();
    }
}

void Room::welcome_all() {
    if (hosting_ && world_)
        for (auto &[peer, other] : others_)
            if (!other.name.empty() && !other.welcomed)
                welcome(peer, other);
}

const Creature *Room::creature(std::uint8_t map, std::uint8_t spawn, std::uint32_t now_ms) const {
    const auto seen = seen_.find({map, spawn});
    return seen != seen_.end() && now_ms - seen->second.at_ms <= creature_ms ? &seen->second.creature : nullptr;
}

std::optional<Hit> Room::next_hit() {
    if (hits_.empty())
        return std::nullopt;
    const Hit hit = hits_.front();
    hits_.pop_front();
    return hit;
}

std::optional<Shot> Room::next_shot() {
    if (shots_.empty())
        return std::nullopt;
    const Shot shot = shots_.front();
    shots_.pop_front();
    return shot;
}

std::optional<ToldCast> Room::next_cast(std::uint32_t now_ms) {
    for (auto &[peer, other] : others_) {
        const std::uint32_t shown = other.clock.at(now_ms) - shown_late_ms;
        while (!other.casts.empty()) {
            const auto since = static_cast<std::int32_t>(shown - other.casts.front().told_ms);
            if (since < 0 && since > -static_cast<std::int32_t>(cast_late_ms))
                break; // (not yet; told further ahead, it is of no clock known here)
            const Cast cast = other.casts.front();
            other.casts.pop_front();
            if (since >= 0 && since < static_cast<std::int32_t>(cast_late_ms))
                return ToldCast{cast, peer};
        }
    }
    return std::nullopt;
}

std::optional<ToldNews> Room::next_news() {
    if (news_.empty())
        return std::nullopt;
    ToldNews told = std::move(news_.front());
    news_.pop_front();
    return told;
}

bool Room::take_save() { return std::exchange(save_asked_, false); }
bool Room::take_world_changed() { return std::exchange(world_changed_, false); }
bool Room::take_saved() { return std::exchange(saved_, false); }
bool Room::take_wipe() { return std::exchange(wiped_, false); }

} // namespace port::coop
