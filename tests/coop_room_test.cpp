// coop_room_test: rooms of a host and guests in memory: the world on arrival, poses smoothed, hits, saves, someone sent
// away, the host leaving; and what a guest that forges its messages gets, which is nothing.
#include "coop_rejoin.hpp"
#include "coop_room.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>

using namespace port::coop;

#define CHECK(x) ((x) ? (void)0 : (std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x), std::exit(1)))

namespace {

// Everyone's mail; peers are 1, 2, 3... in the order they came
struct Post {
    std::map<PeerId, std::deque<Wire::Event>> mail;
    std::vector<PeerId> removed;   // by the host, from the service
    std::optional<Listing> listed; // the host's last
    void join(PeerId peer) {
        const PeerId first = mail.empty() ? 0 : mail.begin()->first;
        mail[peer].push_back({Wire::Kind::joined, peer, first, {}, {}});
        for (auto &[other, events] : mail)
            if (other != peer) {
                events.push_back({Wire::Kind::peer_open, peer, 0, {}, {}});
                mail[peer].push_back({Wire::Kind::peer_open, other, 0, {}, {}});
            }
    }
    void leave(PeerId peer) {
        mail.erase(peer);
        for (auto &[other, events] : mail)
            events.push_back({Wire::Kind::peer_closed, peer, 0, {}, {}});
    }
};

class Mailbox : public Wire {
public:
    Mailbox(Post &post, PeerId self) : post_(post), self_(self) { post.join(self); }
    std::optional<Event> poll() override {
        auto &mail = post_.mail[self_];
        if (mail.empty())
            return std::nullopt;
        Event event = std::move(mail.front());
        mail.pop_front();
        return event;
    }
    bool send(PeerId peer, bool, std::span<const std::uint8_t> bytes) override {
        if (!post_.mail.contains(peer))
            return false;
        post_.mail[peer].push_back({Kind::packet, self_, 0, {bytes.begin(), bytes.end()}, {}});
        return true;
    }
    void drop(PeerId) override {}
    void remove(PeerId peer) override { post_.removed.push_back(peer); }
    void describe(const Listing &listing) override { post_.listed = listing; }

private:
    Post &post_;
    PeerId self_;
};

struct Machine {
    std::array<std::uint8_t, 0x8000> flags{};
    std::array<std::uint8_t, 380> pack{};
    std::unique_ptr<Room> owned; // (a room is 400 KB: three on the stack are more than Windows gives)
    Room &room;
    Machine(Post &post, PeerId self, const char *name, bool hosting, std::uint64_t install = 0, HostMemory memory = {})
        : owned(std::make_unique<Room>(std::make_unique<Mailbox>(post, self), Hello{name, install}, hosting, std::move(memory))), room(*owned) {}
    void share() { room.share({{flags, RegionKind::state}, {pack, RegionKind::counts}}); }
};

void arrive(Machine &host, Machine &guest) {
    for (int i = 0; i < 6; ++i) {
        guest.room.poll(0, true);
        host.room.poll(0, true);
    }
    CHECK(guest.room.stage() == Stage::arriving);
    CHECK(guest.flags != host.flags || guest.pack != host.pack); // nothing of its game changes before it shares it
    guest.share();
    guest.room.arrived();
    CHECK(guest.room.stage() == Stage::playing && guest.flags == host.flags && guest.pack == host.pack);
}

void play_together() {
    Post post;
    Machine host(post, 1, "Host", true);
    host.flags[0x7000] = 7;
    host.pack[4] = 3;
    host.share();
    host.room.stand({77, 9, {100, 0, -100}, 1});
    host.room.poll(0, true);
    Machine one(post, 2, "One", false), two(post, 3, "Two", false);
    arrive(host, one);
    CHECK(one.room.arrival().map == 9 && one.room.arrival().place[2] == -100);
    arrive(host, two);
    one.room.poll(0, true); // (Two has come)
    two.room.poll(0, true);

    one.flags[5] = 1; // One opens a door, and takes a thing
    one.pack[4] = 4;
    one.room.tell_world();
    host.room.poll(10, true);
    host.room.tell_world(); // (what the pack came to)
    two.room.poll(10, true);
    CHECK(two.flags[5] == 1 && two.pack == host.pack && host.pack[4] == 4);

    for (std::uint32_t t = 0; t <= 200; t += 50) { // walking 1 unit a millisecond, shown a tenth of a second late
        Pose pose;
        pose.told_ms = 0xFFFFFFB0 + t; // (its clock may come round)
        pose.place = {static_cast<float>(t), 0, 0};
        one.room.tell(pose);
        two.room.poll(1000 + t, true);
    }
    const auto shown = two.room.players(1225);
    CHECK(shown.size() == 2 && !shown[0].here && shown[1].name == "One" && shown[1].here);
    CHECK(std::fabs(shown[1].pose.place[0] - 125) < 1);
    CHECK(!two.room.players(9000)[1].here && two.room.players(9000)[1].heard && two.room.players(9000)[1].pose.place[0] == 200); // (its last)

    // A steady walk, its packets as much as 30 ms late: what is shown of it is as steady. (Its clock has stood for 7 s.)
    float last = 0, least = 1e9f, most = 0;
    for (std::uint32_t frame = 0; frame < 300; ++frame) {
        Pose pose;
        pose.told_ms = 5000 + frame * 33;
        pose.place = {static_cast<float>(frame * 33), 0, 0};
        one.room.tell(pose);
        const std::uint32_t late = (frame * 7919u) % 31u;
        two.room.poll(20000 + frame * 33 + late, true);
        const float at = two.room.players(20000 + frame * 33 + 32)[1].pose.place[0];
        if (frame > 30) {
            least = std::min(least, at - last);
            most = std::max(most, at - last);
        }
        last = at;
    }
    CHECK(least > 30.5f && most < 35.5f);

    one.room.tell(Hit{9, 3, 72, 40});
    one.room.tell(Shot{9, 3, 72, 5, {1, 2, 3}, 0, 0});
    two.room.poll(31000, true);
    const auto hit = two.room.next_hit();
    CHECK(hit && hit->damage == 40 && !two.room.next_hit());
    const auto shot = two.room.next_shot();
    CHECK(shot && shot->magic == 5 && shot->place[2] == 3 && !two.room.next_shot());
    for (const std::uint32_t t : {50000u, 50033u}) { // a spell is seen with the pose it was cast in, a tenth of a second late
        Pose pose;
        pose.told_ms = t;
        one.room.tell(pose);
        two.room.poll(40000 + t - 50000, true);
    }
    one.room.tell(Cast{50033, 9, 5, 0, {1, 2, 3}, 0, 0});
    one.room.tell(Cast{50050, 9, 6, 0, {}, 0, 0});
    one.room.tell(Cast{90000, 9, 7, 0, {}, 0, 0}); // (of no clock: dropped)
    two.room.poll(40040, true);
    CHECK(!two.room.next_cast(40100));
    const auto cast = two.room.next_cast(40135);
    CHECK(cast && cast->cast.magic == 5 && cast->by == 2 && !two.room.next_cast(40135));
    CHECK(two.room.next_cast(40155)->cast.magic == 6 && !two.room.next_cast(40155));
    one.room.tell(Cast{50060, 9, 8, 0, {}, 0, 0}); // (taken from under a menu, much later)
    two.room.poll(42000, true);
    CHECK(!two.room.next_cast(42000));
    for (int i = 0; i < 100; ++i)
        one.room.tell(Cast{52000, 9, 8, 0, {}, 0, 0});
    two.room.poll(42010, true);
    int kept = 0;
    while (two.room.next_cast(42110))
        ++kept;
    CHECK(kept == 32);
    one.room.tell(News{0, 6, 1, 0});
    two.room.tell(News{0, 0, 0, 30});
    host.room.poll(1290, true);
    two.room.poll(31000, true);
    const auto found = two.room.next_news();
    CHECK(found && found->news.item == 6 && found->by == "One" && !two.room.next_news());
    const auto first = host.room.next_news(), second = host.room.next_news();
    CHECK(first && second && first->news.item == 6 && second->news.gold == 30 && !host.room.next_news());

    const Gear sword{151}, shield{0, 221};
    one.room.wear(sword); // One has the sword first; Two, who has not heard so, puts it on too
    two.room.wear(sword);
    for (Machine *each : {&host, &one, &two})
        each->room.poll(31000, false); // (with a menu open too)
    for (Machine *each : {&host, &one, &two})
        CHECK(wearer_of(each->room.wearers(), 151) == 2 && wearer_of(each->room.wearers(), 0) == 0);
    CHECK(two.room.name_of(2) == "One" && two.room.name_of(9).empty());
    for (Machine *each : {&host, &one, &two}) // (a colour is a seat's: the same on every machine)
        CHECK(each->room.seat_of(1) == 0 && each->room.seat_of(2) == 1 && each->room.seat_of(3) == 2 && !each->room.seat_of(9) && !each->room.seat_of(0));
    two.room.wear(shield);
    one.room.wear(shield);
    two.room.wear(sword); // it let the shield go, and so One has it
    for (Machine *each : {&host, &one, &two})
        each->room.poll(31000, false);
    for (Machine *each : {&host, &one, &two})
        CHECK(wearer_of(each->room.wearers(), 151) == 3 && wearer_of(each->room.wearers(), 221) == 2);

    one.room.tell(News{0, 7, 1, 0}); // (taken before all fell, heard after: the last save has it lying there still)
    host.room.poll(1295, true);
    one.room.ask_save();
    host.room.poll(1300, true);
    CHECK(host.room.take_save() && !host.room.take_save());
    one.room.tell_saved(); // (not a guest's to say)
    host.room.tell_saved();
    one.room.poll(1350, true);
    CHECK(one.room.take_saved() && !one.room.take_saved() && !host.room.take_saved());
    host.room.wipe();
    one.room.poll(1400, true);
    CHECK(one.room.take_wipe() && !host.room.next_news());
    host.room.wear(sword); // (everyone's is free again, and the host's own goes back on first)

    // everyone down: the host's last save, and everyone let in to it
    host.pack[4] = 1;
    host.share();
    one.pack[4] = 50; // (what it had goes)
    for (Machine *guest : {&one, &two})
        guest->room.poll(1450, true);
    host.room.welcome_all();
    for (Machine *guest : {&one, &two}) {
        guest->room.poll(1450, true);
        CHECK(guest->room.stage() == Stage::arriving);
        guest->share();
        guest->room.arrived();
        CHECK(guest->pack[4] == 1 && wearer_of(guest->room.wearers(), 151) == 1 && wearer_of(guest->room.wearers(), 221) == 0);
    }
    // with a menu open the world waits, whole and in order
    host.pack[4] = 9;
    host.room.tell_world();
    one.room.poll(1460, false);
    CHECK(one.pack[4] == 1);
    one.room.poll(1470, true);
    CHECK(one.pack[4] == 9 && one.room.take_world_changed() && !one.room.take_world_changed());

    two.room.wear(shield);
    host.room.poll(1480, true);
    one.room.poll(1480, true);
    CHECK(wearer_of(one.room.wearers(), 221) == 3); // (and it goes back to the pack when Two is sent away)
    CHECK(!one.room.send_away(3) && host.room.send_away(3));
    two.room.poll(1500, true);
    CHECK(two.room.stage() == Stage::over);
    one.room.poll(1500, true);
    CHECK(wearer_of(one.room.wearers(), 221) == 0);
    CHECK(one.room.seat_of(2) == 1 && !one.room.seat_of(3)); // (its seat is free, and One keeps its own)
    CHECK(host.room.refused() == 0 && one.room.refused() == 0 && two.room.refused() == 0); // honest play refuses nothing
    post.leave(1);
    one.room.poll(1600, true);
    CHECK(one.room.stage() == Stage::over && one.room.why() == "The host has left." && one.room.ending() == Ending::lost);
}

// The host's connection breaks: its new room knows who was sent away and who sat where, and its guests can tell the world they
// were in. One that leaves for good says so
void lost_and_back() {
    HostMemory memory;
    {
        Post post;
        Machine host(post, 1, "Host", true, 100);
        host.flags[0] = 1;
        host.share();
        host.room.stand({77, 9, {}, 0});
        Machine one(post, 2, "One", false, 200);
        arrive(host, one);
        Machine two(post, 3, "Two", false, 300), bad(post, 4, "Bad", false, 400);
        arrive(host, two);
        arrive(host, bad);
        CHECK(host.room.send_away(4));
        host.room.wipe();
        host.share();
        host.room.welcome_all();
        one.room.poll(0, true);
        CHECK(one.room.arrival().wipes == 1);
        post.mail[1].push_back({Wire::Kind::failed, 0, 0, {}, "The connection was lost.", Ending::lost});
        host.room.poll(10, true);
        CHECK(host.room.stage() == Stage::over && host.room.ending() == Ending::lost && host.room.memory().wipes == 1);
        memory = host.room.memory();
    }
    Post post;
    Machine host(post, 11, "Host", true, 100, memory);
    host.flags[0] = 2;
    host.room.poll(20, true); // (open before its world is shared: nobody is let in yet)
    Machine two(post, 13, "Two", false, 300);
    for (int i = 0; i < 4; ++i) {
        host.room.poll(20, true);
        two.room.poll(20, true);
    }
    CHECK(two.room.stage() == Stage::waiting && !host.room.shared());
    host.share();
    host.room.stand({77, 9, {}, 0});
    host.room.welcome_all();
    arrive(host, two);
    CHECK(two.room.arrival().world == 77 && two.room.arrival().wipes == 1);
    Machine one(post, 14, "One", false, 200), bad(post, 15, "Bad", false, 400);
    arrive(host, one);
    for (int i = 0; i < 4; ++i) {
        bad.room.poll(30, true);
        host.room.poll(30, true);
    }
    CHECK(host.room.seat_of(14) == 1 && host.room.seat_of(13) == 2); // (the colours they had)
    CHECK(bad.room.stage() == Stage::over && bad.room.ending() == Ending::for_good);
    one.room.tell_ended(); // (not a guest's to say)
    host.room.tell_ended();
    one.room.poll(40, true);
    two.room.poll(40, true);
    CHECK(one.room.stage() == Stage::over && one.room.ending() == Ending::for_good && two.room.ending() == Ending::for_good);
}

// A guest is back before the service has given up the one it was
void ghost() {
    Post post;
    Machine host(post, 1, "Host", true, 100);
    host.flags[0] = 1;
    host.share();
    Machine was(post, 2, "One", false, 200);
    arrive(host, was);
    was.room.wear(Gear{151});
    host.room.poll(0, true);
    Machine same(post, 3, "One", false, 200); // (both are heard: another copy of the same install, and a player like any)
    arrive(host, same);
    same.room.tell(Pose{});
    was.room.tell(Pose{});
    host.room.poll(1000, true);
    CHECK(host.room.players(1000).size() == 2 && host.room.seat_of(3) == 2);
    Pose pose;
    pose.number = 1;
    for (std::uint32_t now = 1500; now <= 5000; now += 500) {
        pose.told_ms = now;
        same.room.tell(pose);
        host.room.poll(now, true);
    }
    CHECK(host.room.players(5000).size() == 1 && host.room.seat_of(3) == 1 && !host.room.seat_of(2));
    CHECK(wearer_of(host.room.wearers(), 151) == 0); // (what it had on can be put on again)
    post.leave(2);
    host.room.poll(5100, true);
    CHECK(host.room.players(5100).size() == 1);
}

void when_to_rejoin() {
    const std::uint32_t start = 0xFFFFF000; // (the clock comes round on the way)
    Rejoin rejoin(start, 500);
    CHECK(!rejoin.due(start + 1499) && rejoin.due(start + 1500));
    rejoin.tries(start + 1500);
    CHECK(!rejoin.due(start + 9000) && !rejoin.too_long(start + 31499) && rejoin.too_long(start + 31500));
    rejoin.failed(start + 2000);
    CHECK(!rejoin.due(start + 10499) && rejoin.due(start + 10500) && !rejoin.over(start + 119999) && rejoin.over(start + 120000));
    rejoin.tries(start + 119000); // (one begun in time may end late)
    CHECK(!rejoin.over(start + 125000));
    int tries = 0; // one address may ask the service 30 times a minute, and four may play from it
    Rejoin quick(0, 0);
    for (std::uint32_t now = 0; now < 60000; now += 16)
        if (quick.due(now)) {
            ++tries;
            quick.failed(now);
        }
    CHECK(tries == 8);
}

// Two that change one thing at the same moment end with the same, whichever comes to the host first
void changed_at_once() {
    std::mt19937 random(11);
    Post post;
    Machine host(post, 1, "Seath", true), a(post, 2, "Guyra", false);
    host.flags[0] = 1;
    host.share();
    arrive(host, a);
    Machine b(post, 3, "Leon", false);
    a.room.poll(0, true);
    arrive(host, b);
    Machine *all[] = {&host, &a, &b};
    for (int round = 0; round < 4000; ++round) {
        Machine &one = *all[random() % 3];
        if (random() % 2)
            one.flags[100 + random() % 12] = static_cast<std::uint8_t>(random());
        if (std::uint8_t &count = one.pack[random() % 6]; random() % 2) // found and used up, often the last one or one too many
            count = static_cast<std::uint8_t>(std::clamp(static_cast<int>(count) + static_cast<int>(random() % 41) - 20, 0, 99));
        if (random() % 2)
            one.room.tell_world();
        if (random() % 2)
            all[random() % 3]->room.poll(round * 100, random() % 3 != 0);
    }
    for (int i = 0; i < 8; ++i)
        for (Machine *each : all) {
            each->room.tell_world();
            each->room.poll(400000 + i * 1000, true);
        }
    CHECK(a.flags == host.flags && a.pack == host.pack);
    CHECK(b.flags == host.flags && b.pack == host.pack);
    CHECK(host.room.refused() == 0 && a.room.refused() == 0 && b.room.refused() == 0);
}

// Whoever the host sent away is not let in again, under any name; someone else is
void sent_away_for_good() {
    Post post;
    Machine host(post, 1, "Host", true, 100);
    host.share();
    host.flags[1] = 9;
    host.room.poll(0, true);
    Machine guest(post, 2, "Guest", false, 200);
    arrive(host, guest);
    CHECK(host.room.send_away(2));
    guest.room.poll(10, true);
    CHECK(guest.room.stage() == Stage::over);
    host.room.poll(100, true); // (time for its game to hear it and leave)
    CHECK(post.removed.empty());
    host.room.poll(2000, true);
    host.room.poll(4000, true);
    CHECK(post.removed == std::vector<PeerId>{2});
    post.leave(2);
    Machine again(post, 3, "Another", false, 200);
    for (int i = 0; i < 6; ++i) {
        again.room.poll(20, true);
        host.room.poll(20, true);
    }
    CHECK(again.room.stage() == Stage::over && again.room.why() == "The host sent you out of the room.");
    CHECK(again.flags[1] == 0 && host.room.players(20).empty());
    post.leave(3);
    Machine friendly(post, 4, "Guest", false, 300);
    arrive(host, friendly);
    Machine third(post, 5, "Third", false, 400);
    arrive(host, third);
    for (const auto &event : post.mail[4]) // (an install is the host's alone to know)
        if (event.kind == Wire::Kind::packet && event.peer == 5)
            if (const auto message = decode(event.bytes); message && std::holds_alternative<Hello>(*message))
                CHECK(std::get<Hello>(*message).install == 0);
}

// The host's rules come with the world and when they change; a guest's own count for nothing
void rules() {
    Post post;
    Machine host(post, 1, "Host", true);
    host.flags[0] = 1;
    host.share();
    host.room.set_rules({2, 0, false});
    Machine one(post, 2, "One", false), two(post, 3, "Two", false);
    arrive(host, one);
    arrive(host, two);
    CHECK((one.room.rules() == Rules{2, 0, false}));
    host.room.set_rules({3, 1, true});
    one.room.poll(10, true);
    CHECK((one.room.rules() == Rules{3, 1, true}));
    one.room.set_rules({});
    const auto forged = encode(Rules{});
    post.mail[1].push_back({Wire::Kind::packet, 2, 0, forged, {}});
    post.mail[3].push_back({Wire::Kind::packet, 2, 0, forged, {}});
    host.room.poll(20, true);
    two.room.poll(20, true);
    CHECK((host.room.rules() == Rules{3, 1, true} && two.room.rules() == Rules{3, 1, true} && one.room.rules() == Rules{3, 1, true}));
    CHECK(host.room.refused() == 1 && two.room.refused() == 1);
    host.room.stand({1, 12, {}, 0});
    host.room.poll(30, true);
    CHECK((post.listed == Listing{12, Rules{3, 1, true}}));
}

void codes_taken_and_empty() {
    Post post;
    Machine guest(post, 1, "Guest", false); // no one hosts it
    guest.room.poll(0, true);
    CHECK(guest.room.stage() == Stage::over);
    Machine host(post, 2, "Host", true);
    host.room.poll(0, true);
    CHECK(host.room.stage() == Stage::over);
}

void forged() {
    Post post;
    Machine host(post, 1, "Host", true);
    host.flags[1] = 9;
    host.share();
    host.room.poll(0, true);
    Machine guest(post, 2, "Guest", false);
    arrive(host, guest);
    const auto say = [&](const Message &message, PeerId from, PeerId to) {
        post.mail[to].push_back({Wire::Kind::packet, from, 0, encode(message), {}});
    };
    post.join(4); // a machine of its own making
    host.room.poll(0, true);
    guest.room.poll(0, true);
    const std::vector<std::uint8_t> run{0, 1, 0, 1, 0, 66};
    say(World{run}, 4, 1);          // before it said who it is
    say(Hit{9, 1, 1, 9999}, 4, 1);
    say(Pose{}, 4, 1);
    say(Save{}, 4, 1);
    say(News{0, 6, 1, 0}, 4, 1);
    say(Wear{{151}}, 4, 1);
    host.room.poll(0, true);
    CHECK(host.flags[1] == 9 && !host.room.next_hit() && !host.room.take_save() && !host.room.next_news() && host.room.wearers().empty() && host.room.refused() == 6);
    CHECK(host.room.players(0).size() == 1);
    say(Hello{"Forger"}, 4, 2);     // to a guest, as if it were the host
    say(World{run}, 4, 2);
    say(Welcome{}, 4, 2);
    say(Wipe{}, 4, 2);
    say(Saved{}, 4, 2);
    say(SentAway{}, 4, 2);
    say(Ended{}, 4, 2);
    say(Wearers{{{4, {151}}}}, 4, 2);
    guest.room.poll(0, true);
    CHECK(guest.flags[1] == 9 && !guest.room.take_wipe() && !guest.room.take_saved() && guest.room.stage() == Stage::playing && guest.room.wearers().empty() && guest.room.refused() == 7);
    say(Hello{"Forger"}, 4, 1);
    say(Hello{"Host"}, 4, 1);       // a second name
    say(World{{1, 0, 0, 1, 0, 100}}, 4, 1);
    for (int i = 0; i < 5000; ++i)  // a flood
        say(Hit{9, 1, 1, 1}, 4, 1);
    host.room.poll(10, true);
    CHECK(host.room.players(10)[1].name == "Forger" && host.pack[0] == 0);
    int hits = 0;
    while (host.room.next_hit())
        ++hits;
    CHECK(hits > 0 && hits <= 200);

    std::mt19937 random(1);
    for (int i = 0; i < 50000; ++i) { // bytes of any kind
        std::vector<std::uint8_t> bytes(random() % 60);
        for (auto &byte : bytes)
            byte = static_cast<std::uint8_t>(random());
        if (bytes.size() > 1) {
            bytes[0] = encode(Save{})[0]; // (the version, so that the rest is read)
            bytes[1] %= std::variant_size_v<Message>;
        }
        post.mail[2].push_back({Wire::Kind::packet, 4, 0, bytes, {}});
        guest.room.poll(static_cast<std::uint32_t>(i), true);
    }
    CHECK(guest.room.stage() == Stage::playing && guest.flags[1] == 9);
}

} // namespace

int main() {
    play_together();
    changed_at_once();
    sent_away_for_good();
    codes_taken_and_empty();
    rules();
    lost_and_back();
    ghost();
    when_to_rejoin();
    forged();
    return 0;
}
