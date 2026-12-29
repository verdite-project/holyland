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
    std::array<std::uint8_t, 4> purse{};
    SharedWorld world{{{flags, RegionKind::state}, {pack, RegionKind::counts}, {dropped, RegionKind::dropped_items}, {triggers, RegionKind::trigger_items}, {purse, RegionKind::purse}}};
    bool same(const Game &other) const {
        return flags == other.flags && pack == other.pack && dropped == other.dropped && triggers == other.triggers && purse == other.purse;
    }
    bool valid() const {
        return region_valid(RegionKind::counts, pack) && region_valid(RegionKind::dropped_items, dropped) && region_valid(RegionKind::trigger_items, triggers) && region_valid(RegionKind::purse, purse);
    }
};

void kept_the_same() {
    Game a, b;
    std::mt19937 random(1);
    CHECK(a.world.changes(1000).empty());
    for (int round = 0; round < 2000; ++round) {
        Game &from = round % 2 ? a : b, &to = round % 2 ? b : a;
        for (int i = 0; i < 20; ++i)
            from.flags[random() % from.flags.size()] = static_cast<std::uint8_t>(random());
        from.pack[random() % from.pack.size()] = static_cast<std::uint8_t>(random() % 100);
        from.dropped[(random() % 16) * 0x14 + 0x0C] = static_cast<std::uint8_t>(random());
        for (auto runs = from.world.changes(64); !runs.empty(); runs = from.world.changes(64)) {
            CHECK(runs.size() <= 64);
            CHECK(to.world.accept(runs));
        }
        CHECK(a.same(b));
        CHECK(to.world.changes(1000).empty()); // what came from the other is not told back
    }
    Game late;
    for (const auto &runs : a.world.everything(1000))
        CHECK(runs.size() <= 1000 && late.world.accept(runs));
    CHECK(late.same(a) && late.world.changes(1000).empty());
}

// both take a potion at the same moment: two are gone, on both
void counts_add_up() {
    Game a, b;
    a.pack[3] = b.pack[3] = 5;
    a.world.forget_changes();
    b.world.forget_changes();
    a.pack[3] = 4;
    b.pack[3] = 4;
    const auto from_a = a.world.changes(100), from_b = b.world.changes(100);
    CHECK(a.world.accept(from_b) && b.world.accept(from_a));
    CHECK(a.pack[3] == 3 && b.pack[3] == 3);
    // and a change not told yet outlives another's that arrives before it goes
    a.pack[3] = 6;
    b.pack[3] = 2;
    CHECK(a.world.accept(b.world.changes(100)));
    CHECK(a.pack[3] == 5 && b.world.accept(a.world.changes(100)) && b.pack[3] == 5);
}

// 1000 of gold; one spends 300 as the other finds 70
void purse_adds_up() {
    Game a, b;
    const auto put = [](Game &game, int gold) {
        for (int i = 0; i < 4; ++i)
            game.purse[i] = static_cast<std::uint8_t>(gold >> (8 * i));
    };
    const auto gold = [](const Game &game) { return game.purse[0] | game.purse[1] << 8 | game.purse[2] << 16 | game.purse[3] << 24; };
    put(a, 1000);
    CHECK(b.world.accept(a.world.changes(100)) && gold(b) == 1000);
    put(a, 700);
    put(b, 1070);
    const auto from_a = a.world.changes(100), from_b = b.world.changes(100);
    CHECK(a.world.accept(from_b) && b.world.accept(from_a) && gold(a) == 770 && gold(b) == 770);
    CHECK(a.world.accept(std::vector<std::uint8_t>{0x84, 0, 0, 4, 0, 0xFF, 0xFF, 0xFF, 0x7F}) && gold(a) == purse_most);
    CHECK(a.world.accept(std::vector<std::uint8_t>{0x84, 0, 0, 4, 0, 0, 0, 0, 0x80}) && gold(a) == 0);
    CHECK(!a.world.accept(std::vector<std::uint8_t>{4, 0, 0, 4, 0, 0, 0, 0, 0x80}) && !a.world.accept(std::vector<std::uint8_t>{4, 0, 0, 1, 0, 5}));
}

void refused() {
    Game a;
    const auto stays = [&](std::vector<std::uint8_t> runs) {
        const Game before{a.flags, a.pack, a.dropped, a.triggers, a.purse};
        return !a.world.accept(runs) && a.same(before);
    };
    CHECK(stays({}) && stays({0}) && stays({0, 0, 0, 0, 0}));              // nothing, cut short, an empty run
    CHECK(stays({5, 0, 0, 1, 0, 1}) && stays({0x7F, 0, 0, 1, 0, 1}));      // no such region
    CHECK(stays({0, 0xFF, 0x1F, 2, 0, 1, 1}) && stays({0, 0xFF, 0xFF, 1, 0, 1})); // past the region's end
    CHECK(stays({0x80, 0, 0, 1, 0, 1}));                                   // flags are not added to
    CHECK(stays({1, 0, 0, 1, 0, 100}));                                    // a hundred of a thing
    CHECK(stays({2, 0x0C, 0, 2, 0, 0x7C, 1}));                             // item 380 lying somewhere
    CHECK(stays({3, 0, 0, 1, 0, 0x80}));                                   // a trigger of no map
    CHECK(stays({0, 0, 0, 1, 0, 7, 1, 0, 0, 1, 0, 100}));                  // a good run with a bad one: neither
    CHECK(a.world.accept(std::vector<std::uint8_t>{0x81, 0, 0, 1, 0, 0x80}) && a.pack[0] == 0); // (none less than none)
}

void random_bytes() {
    Game a, b;
    std::mt19937 random(2);
    int taken = 0;
    for (int round = 0; round < 100000; ++round) {
        b.flags[random() % 64] = static_cast<std::uint8_t>(random());
        b.pack[random() % 380] = static_cast<std::uint8_t>(random() % 100);
        b.dropped[(random() % 16) * 0x14 + 0x0C] = static_cast<std::uint8_t>(random());
        auto runs = b.world.changes(200);
        if (runs.empty())
            continue;
        for (int i = 0; i < 2; ++i)
            runs[random() % runs.size()] = static_cast<std::uint8_t>(random());
        taken += a.world.accept(runs);
        CHECK(a.valid());
    }
    CHECK(taken > 100 && taken < 100000);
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
    counts_add_up();
    purse_adds_up();
    refused();
    random_bytes();
    creatures_have_one_machine();
    return 0;
}
