// coop_room_test: rooms of a host and guests in memory: the world on arrival, poses smoothed, hits, saves, someone sent
// away, the host leaving; and what a guest that forges its messages gets, which is nothing.
#include "coop_room.hpp"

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

private:
    Post &post_;
    PeerId self_;
};

struct Machine {
    std::array<std::uint8_t, 0x8000> flags{};
    std::array<std::uint8_t, 380> pack{};
    std::unique_ptr<Room> owned; // (a room is 400 KB: three on the stack are more than Windows gives)
    Room &room;
    Machine(Post &post, PeerId self, const char *name, bool hosting)
        : owned(std::make_unique<Room>(std::make_unique<Mailbox>(post, self), name, hosting)), room(*owned) {}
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
    CHECK(!two.room.players(9000)[1].here);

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
    two.room.poll(31000, true);
    const auto hit = two.room.next_hit();
    CHECK(hit && hit->damage == 40 && !two.room.next_hit());
    one.room.ask_save();
    host.room.poll(1300, true);
    CHECK(host.room.take_save() && !host.room.take_save());
    host.room.wipe();
    one.room.poll(1400, true);
    CHECK(one.room.take_wipe());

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
        CHECK(guest->pack[4] == 1);
    }
    // with a menu open the world waits, whole and in order
    host.pack[4] = 9;
    host.room.tell_world();
    one.room.poll(1460, false);
    CHECK(one.pack[4] == 1);
    one.room.poll(1470, true);
    CHECK(one.pack[4] == 9 && one.room.take_world_changed() && !one.room.take_world_changed());

    CHECK(!one.room.send_away(3) && host.room.send_away(3));
    two.room.poll(1500, true);
    CHECK(two.room.stage() == Stage::over);
    CHECK(host.room.refused() == 0 && one.room.refused() == 0 && two.room.refused() == 0); // honest play refuses nothing
    post.leave(1);
    one.room.poll(1600, true);
    CHECK(one.room.stage() == Stage::over && one.room.why() == "The host has left.");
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
    CHECK(a.flags == host.flags);
    CHECK(b.flags == host.flags);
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
    host.room.poll(0, true);
    CHECK(host.flags[1] == 9 && !host.room.next_hit() && !host.room.take_save() && host.room.refused() == 4);
    CHECK(host.room.players(0).size() == 1);
    say(Hello{"Forger"}, 4, 2);     // to a guest, as if it were the host
    say(World{run}, 4, 2);
    say(Welcome{}, 4, 2);
    say(Wipe{}, 4, 2);
    say(SentAway{}, 4, 2);
    guest.room.poll(0, true);
    CHECK(guest.flags[1] == 9 && !guest.room.take_wipe() && guest.room.stage() == Stage::playing && guest.room.refused() == 4);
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
            bytes[0] = 1;
            bytes[1] %= 10;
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
    codes_taken_and_empty();
    forged();
    return 0;
}
