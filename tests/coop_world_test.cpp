// coop_world_test: two machines' worlds kept the same by runs of changes, counts that add up, what must be refused and
// leaves the game as it was, random bytes; and the creatures' machines, simulated with a slow network.
#include "coop_owners.hpp"
#include "coop_world.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <random>

using namespace port::coop;

#define CHECK(x) ((x) ? (void)0 : (std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x), std::exit(1)))

namespace {

struct Game {
    std::array<std::uint8_t, 0x2000> flags{};
    std::array<std::uint8_t, 380> pack{};
    std::array<std::uint8_t, 0x14 * 16> dropped{};
    std::array<std::uint8_t, 20> triggers{};
    std::array<std::uint8_t, 8> totals{};
    std::array<std::uint8_t, 30> spells{};
    std::array<std::uint8_t, 0x22 * 3> gear{};
    SharedWorld world;
    explicit Game(Side side) : world{side, {{flags, RegionKind::state}, {pack, RegionKind::counts}, {dropped, RegionKind::dropped_items}, {triggers, RegionKind::trigger_items},
                       {totals, RegionKind::totals}, {spells, RegionKind::spell_levels}, {gear, RegionKind::gear}}} {}
    std::uint32_t total(int n) const {
        return totals[n * 4] | totals[n * 4 + 1] << 8 | totals[n * 4 + 2] << 16 | static_cast<std::uint32_t>(totals[n * 4 + 3]) << 24;
    }
    void set_total(int n, std::uint32_t value) {
        for (int i = 0; i < 4; ++i)
            totals[n * 4 + i] = static_cast<std::uint8_t>(value >> (8 * i));
    }
    bool same(const Game &other) const {
        return flags == other.flags && pack == other.pack && dropped == other.dropped && triggers == other.triggers && totals == other.totals && spells == other.spells && gear == other.gear;
    }
    bool valid() const {
        return region_valid(RegionKind::counts, pack) && region_valid(RegionKind::dropped_items, dropped) && region_valid(RegionKind::trigger_items, triggers) &&
               region_valid(RegionKind::totals, totals) && region_valid(RegionKind::spell_levels, spells) && region_valid(RegionKind::gear, gear);
    }
};

// What one tells, the other has; a sum's outcome is then told back by the host
void kept_the_same() {
    Game host(Side::host), guest(Side::guest);
    std::mt19937 random(1);
    CHECK(host.world.changes(1000).empty());
    for (int round = 0; round < 2000; ++round) {
        Game &from = round % 2 ? host : guest, &to = round % 2 ? guest : host;
        for (int i = 0; i < 20; ++i)
            from.flags[random() % from.flags.size()] = static_cast<std::uint8_t>(random());
        from.pack[random() % from.pack.size()] = static_cast<std::uint8_t>(random() % 100);
        from.dropped[(random() % 16) * 0x14 + 0x0C] = static_cast<std::uint8_t>(random());
        from.spells[random() % 30] = static_cast<std::uint8_t>(random() % 4);
        from.gear[(random() % 3) * 0x22 + 0x12] = static_cast<std::uint8_t>(random() % 101);
        from.set_total(static_cast<int>(random() % 2), random() % 1000000);
        for (auto runs = from.world.changes(64); !runs.empty(); runs = from.world.changes(64)) {
            CHECK(runs.size() <= 64);
            CHECK(to.world.accept(runs));
        }
        CHECK(host.same(guest));
        for (auto runs = host.world.changes(64); !runs.empty(); runs = host.world.changes(64))
            CHECK(&to == &host && guest.world.accept(runs));
        CHECK(host.same(guest) && guest.world.changes(1000).empty());
    }
    Game late(Side::guest);
    for (const auto &runs : host.world.everything(2000))
        CHECK(runs.size() <= 2000 && late.world.accept(runs));
    CHECK(late.same(host) && late.world.changes(1000).empty());
}

// Two take a potion, and two kill, at the same moment: both count, with everyone
void sums_add_up() {
    Game host(Side::host), guest(Side::guest);
    for (Game *each : {&host, &guest}) {
        each->pack[3] = 5;
        each->pack[4] = 1;
        each->set_total(1, 65500);
        each->world.forget_changes();
        each->pack[3] = 4;
        each->pack[4] = 0; // the last one, by both
        each->set_total(1, 65500 + (each == &host ? 30 : 300)); // (over a carry into the next byte)
    }
    std::deque<std::vector<std::uint8_t>> untaken{guest.world.changes(100)};
    CHECK(guest.world.accept(host.world.changes(100), untaken)); // the host's went out before it heard the guest's
    CHECK(guest.pack[3] == 3 && guest.pack[4] == 0 && guest.total(1) == 65830);
    guest.pack[3] = 6; // (found since, and not told yet)
    CHECK(host.world.accept(untaken[0]) && host.pack[3] == 3 && host.pack[4] == 0 && host.total(1) == 65830);
    CHECK(host.world.passed_on(untaken[0]).empty());
    host.pack[4] = 1; // one more is found
    CHECK(guest.world.accept(host.world.changes(100)));
    CHECK(guest.pack[3] == 6 && guest.pack[4] == 1);
    CHECK(host.world.accept(guest.world.changes(100)) && host.pack[3] == 6 && host.pack[4] == 1);
    guest.set_total(1, 999999);
    host.set_total(1, 70000);
    CHECK(host.world.accept(guest.world.changes(100)) && host.total(1) == 999999);
}

void refused() {
    Game host(Side::host), guest(Side::guest);
    const auto stays = [](Game &game, const std::vector<std::uint8_t> &runs) {
        Game before(Side::host);
        before.flags = game.flags, before.pack = game.pack, before.dropped = game.dropped, before.triggers = game.triggers;
        before.totals = game.totals, before.spells = game.spells, before.gear = game.gear;
        return !game.world.accept(runs) && game.same(before);
    };
    for (Game *game : {&host, &guest}) {
        CHECK(stays(*game, {}) && stays(*game, {0}) && stays(*game, {0, 0, 0, 0, 0}));         // nothing, cut short, an empty run
        CHECK(stays(*game, {7, 0, 0, 1, 0, 1}) && stays(*game, {0x7F, 0, 0, 1, 0, 1}));        // no such region
        CHECK(stays(*game, {0, 0xFF, 0x1F, 2, 0, 1, 1}) && stays(*game, {0, 0xFF, 0xFF, 1, 0, 1})); // past the region's end
        CHECK(stays(*game, {0x80, 0, 0, 1, 0, 1}));                                            // flags are not added to
        CHECK(stays(*game, {2, 0x0C, 0, 2, 0, 0x7C, 1}));                                      // item 380 lying somewhere
        CHECK(stays(*game, {3, 0, 0, 1, 0, 0x80}));                                            // a trigger of no map
        CHECK(stays(*game, {5, 29, 0, 1, 0, 4}));                                              // a spell's fourth level
        CHECK(stays(*game, {6, 0x22 + 0x14, 0, 1, 0, 3}) && stays(*game, {6, 0x12, 0, 1, 0, 101})); // a weapon's fourth, and above whole
        CHECK(stays(*game, {0x84, 1, 0, 4, 0, 1, 0, 0, 0}) && stays(*game, {4, 0, 0, 2, 0, 1, 0})); // a part of a total
    }
    CHECK(stays(host, {1, 0, 0, 1, 0, 5}) && stays(guest, {0x81, 0, 0, 1, 0, 5}));             // a sum told as the other side does
    CHECK(stays(guest, {1, 0, 0, 1, 0, 100}) && stays(guest, {4, 0, 0, 4, 0, 0x40, 0x42, 0x0F, 0})); // a hundred of a thing, a million
    CHECK(stays(host, {0, 0, 0, 1, 0, 7, 1, 0, 0, 1, 0, 1}));                                  // a good run with a bad one: neither
    CHECK(host.world.accept(std::vector<std::uint8_t>{0x84, 0, 0, 4, 0, 0, 0, 0, 0x80}) && host.total(0) == 0); // (none less than none)
    CHECK(host.world.accept(std::vector<std::uint8_t>{0x81, 0, 0, 1, 0, 0x80}) && host.pack[0] == 0);
}

void random_bytes() {
    std::mt19937 random(2);
    for (const Side side : {Side::host, Side::guest}) {
        Game a(side), b(side == Side::host ? Side::guest : Side::host);
        int taken = 0;
        for (int round = 0; round < 50000; ++round) {
            b.flags[random() % 64] = static_cast<std::uint8_t>(random());
            b.pack[random() % 380] = static_cast<std::uint8_t>(random() % 100);
            b.dropped[(random() % 16) * 0x14 + 0x0C] = static_cast<std::uint8_t>(random());
            b.spells[random() % 30] = static_cast<std::uint8_t>(random() % 4);
            b.gear[(random() % 3) * 0x22 + 0x14] = static_cast<std::uint8_t>(random() % 3);
            b.set_total(static_cast<int>(random() % 2), random() % 1000000);
            auto runs = b.world.changes(200);
            if (runs.empty())
                continue;
            const std::deque<std::vector<std::uint8_t>> untaken{a.world.changes(200)};
            for (int i = 0; i < 2; ++i)
                runs[random() % runs.size()] = static_cast<std::uint8_t>(random());
            taken += a.world.accept(runs, untaken);
            CHECK(a.valid());
            a.pack[random() % 380] = static_cast<std::uint8_t>(random() % 100);
        }
        CHECK(taken > 100 && taken < 50000);
    }
}

// Three machines whose players walk about one creature, each told of the others' claims 150 ms late
void creatures_have_one_machine() {
    constexpr int machines = 3;
    struct Claim { std::uint32_t due; int from; std::uint16_t distance; };
    std::array<CreatureOwners, machines> owners{};
    std::array<std::deque<Claim>, machines> on_the_way;
    std::array<int, machines> distance{300, 900, 1500};
    std::mt19937 random(3);
    int wrong = 0, none = 0, handed = 0, last = -1;
    constexpr int ticks = 20000;
    for (int tick = 0; tick < ticks; ++tick) {
        const std::uint32_t now = static_cast<std::uint32_t>(tick) * 33;
        int running = 0, runner = -1;
        for (int i = 0; i < machines; ++i) {
            distance[i] = std::clamp(distance[i] + static_cast<int>(random() % 61) - 30, 50, 3000);
            for (; !on_the_way[i].empty() && on_the_way[i].front().due <= now; on_the_way[i].pop_front())
                owners[i].heard(static_cast<PeerId>(on_the_way[i].front().from + 1), 9, 5, on_the_way[i].front().distance, now);
            if (owners[i].owner(static_cast<PeerId>(i + 1), 9, 5, static_cast<std::uint16_t>(distance[i]), now) != 0)
                continue;
            ++running;
            runner = i;
            for (int to = 0; to < machines; ++to)
                if (to != i)
                    on_the_way[to].push_back({now + 150, i, static_cast<std::uint16_t>(distance[i])});
        }
        wrong += running > 1;
        none += running == 0;
        handed += running == 1 && runner != last;
        if (running == 1)
            last = runner;
    }
    std::printf("two ran it %.1f%% of the time, none %.1f%%, %d handovers in %d s\n", 100.0 * wrong / ticks, 100.0 * none / ticks, handed, ticks / 30);
    CHECK(wrong < ticks / 20 && none < ticks / 20 && handed > 3);
}

} // namespace

int main() {
    kept_the_same();
    sums_add_up();
    refused();
    random_bytes();
    creatures_have_one_machine();
    return 0;
}
