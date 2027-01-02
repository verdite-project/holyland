// randomizer_test: the shuffler on small worlds made to trip it, and on the game's own with many seeds; the list a
// randomized save keeps, whole and damaged.
#include "list.hpp"
#include "shuffle.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <numeric>

using namespace port::randomizer;

#define CHECK(x) ((x) ? (void)0 : (std::printf("%s:%d: %s\n", __FILE__, __LINE__, #x), std::exit(1)))

namespace {

constexpr ItemId kHerb = 6, kKey = 49, kStone = 106, kSword = 160, kIdol = 149;

// Region 0, and two rooms that take a stone each; the ending is in the second. A third, with a way in and none out
struct Rooms {
    std::array<Part, 6> parts{{{PartKind::Spend, 0}, {PartKind::Spend, 1}, {PartKind::Region, 2}, {PartKind::Spend, 2},
                               {PartKind::Item, kKey}, {PartKind::Never, 0}}};
    std::array<Need, 5> needs{{{0, 0}, {0, 1}, {1, 1}, {2, 2}, {4, 1}}};
    std::array<Spend, 3> spends{{{kStone}, {kStone}, {kIdol}}};
    std::array<Way, 5> ways{{{0, 1, 1}, {1, 0, 1}, {0, 2, 2}, {2, 0, 2}, {0, 3, 0}}};
    std::array<ItemNumber, 1> numbers{{{0, 0}}};
    std::vector<Place> places;
    std::array<ItemId, 1> starting{{kIdol}};
    World world() const { return {4, 4, 3, parts, needs, spends, {}, ways, numbers, places, starting, {}, {}}; }
};

Place ground(std::uint16_t region, ItemId item, std::uint16_t need = 0) { return {need, region, item, PlaceKind::Ground, 0, 1}; }

void a_stone_spent_on_the_wrong_room() {
    Rooms rooms;
    rooms.places = {ground(0, kStone), ground(2, kStone)};
    const World world = rooms.world();
    CHECK(can_finish(world, as_on_disc(world)));
    CHECK(!never_stuck(world, as_on_disc(world))); // (the only stone at hand goes to room 1, and the other is in room 2)
    Placement both_outside = as_on_disc(world);
    rooms.places = {ground(0, kStone), ground(1, kStone)};
    CHECK(never_stuck(rooms.world(), as_on_disc(rooms.world())));
}

void nothing_counted_on_past_a_fall() {
    Rooms rooms;
    rooms.places = {ground(3, kStone), ground(3, kStone)};
    CHECK(!can_finish(rooms.world(), as_on_disc(rooms.world())));
}

void a_key_is_not_put_behind_itself() {
    Rooms rooms;
    rooms.places = {ground(0, kStone), ground(0, kStone), ground(0, kKey), ground(0, kHerb, 4), ground(0, kSword, 4)};
    const World world = rooms.world();
    for (std::uint64_t seed = 0; seed < 200; seed++) {
        const auto placed = shuffle(world, Pools{}, seed);
        CHECK(placed);
        CHECK(placed->items[3] != kKey && placed->items[4] != kKey);
        CHECK(never_stuck(world, *placed));
    }
}

void the_disc_can_be_finished() {
    const Placement disc = as_on_disc(world());
    CHECK(disc.items.size() == world().places.size());
    CHECK(can_finish(world(), disc));
    std::printf("the disc's own order: %zu steps, never stuck: %d\n", steps(world(), disc).size(), never_stuck(world(), disc));
}

void the_table_is_whole() {
    const World &w = world();
    for (const Need &need : w.needs)
        CHECK(need.first_part + need.part_count <= w.parts.size());
    for (const Part &part : w.parts) {
        CHECK(part.kind != PartKind::Region || part.value < w.region_count);
        CHECK(part.kind != PartKind::Spend || part.value < w.spends.size());
        CHECK(part.kind != PartKind::Item || part.value < kItemCount);
    }
    for (const Way &way : w.ways)
        CHECK(way.from < w.first_spot && way.to < w.region_count && way.need < w.needs.size());
    for (const Place &place : w.places) {
        CHECK(place.region < w.region_count && place.need < w.needs.size() && place.item > 0 && place.item < kItemCount);
        CHECK(place.first_number + place.number_count <= static_cast<int>(w.numbers.size()));
        CHECK((place.kind == PlaceKind::Kept) == (place.number_count == 0));
    }
    CHECK(w.spends.size() <= 64);
    std::size_t in_maps = 0; // (a save's list has room for a change of every one)
    for (const Place &place : w.places)
        in_maps += place.kind == PlaceKind::Shop ? 0 : place.number_count;
    std::vector<std::uint8_t> block(PORT_RANDOMIZER_BLOCK_SIZE);
    CHECK(write_block({{}, std::vector<Change>(in_maps)}, std::span(block).first<PORT_RANDOMIZER_BLOCK_SIZE>()));
}

bool is_proven(const World &w, const Place &place) {
    return std::ranges::none_of(w.parts_of(place.need), [](const Part &part) { return part.kind == PartKind::Never; });
}

bool opens_something(const World &w, ItemId item) {
    return std::ranges::any_of(w.parts, [&](const Part &part) {
        return (part.kind == PartKind::Item && part.value == item) || (part.kind == PartKind::Spend && w.spends[part.value].item == item);
    });
}

void every_seed_can_be_finished(const Pools &pools, int seeds) {
    const World &w = world();
    const Placement disc = as_on_disc(w);
    std::size_t moved = 0, most = 0, total = 0;
    for (int seed = 1; seed <= seeds; seed++) {
        const auto placed = shuffle(w, pools, static_cast<std::uint64_t>(seed) * 7919);
        CHECK(placed);
        CHECK(never_stuck(w, *placed) && can_finish(w, *placed));
        CHECK(shuffle(w, pools, static_cast<std::uint64_t>(seed) * 7919)->items == placed->items);
        // nothing lost, nothing made
        std::vector<ItemId> before = disc.items, after = placed->items;
        before.insert(before.end(), disc.carried.begin(), disc.carried.end());
        after.insert(after.end(), placed->carried.begin(), placed->carried.end());
        std::ranges::sort(before);
        std::ranges::sort(after);
        CHECK(before == after);
        for (std::size_t i = 0; i < w.places.size(); i++) {
            const Place &place = w.places[i];
            const ItemId item = placed->items[i];
            CHECK(pools.has(place.kind) || item == place.item);
            CHECK(place.kind != PlaceKind::Shop || item >= 150);
            CHECK(place.kind == PlaceKind::Shop || item == place.item || item == kIdol || std::ranges::find(w.no_model, item) == w.no_model.end());
            CHECK(is_proven(w, place) || !opens_something(w, item));
            moved += item != place.item;
        }
        const std::size_t count = steps(w, *placed).size();
        most = std::max(most, count);
        total += count;
    }
    std::printf("%d seeds: %zu places changed and %zu steps each, at most %zu\n", seeds, moved / static_cast<std::size_t>(seeds),
                total / static_cast<std::size_t>(seeds), most);
}

void the_list_comes_back_as_saved() {
    const World &w = world();
    const auto placed = shuffle(w, Pools{.idol = true}, seed_number("KEYSTONE"));
    CHECK(placed);
    List list{{1, 1, 1, 1, 1, 1, 25, "KEYSTONE"}, changes_of(w, *placed)};
    std::array<std::uint8_t, PORT_RANDOMIZER_BLOCK_SIZE> block{};
    CHECK(write_block(list, block));
    const auto back = read_block(block);
    CHECK(back && back->changes == list.changes && back->options.reward_tenths == 25 && back->options.idol);
    CHECK(std::string_view(back->options.seed) == "KEYSTONE");
    for (const std::size_t at : {std::size_t{0}, std::size_t{4}, std::size_t{40}, block.size() - 1}) {
        auto damaged = block;
        damaged[at] ^= 0x40;
        CHECK(!read_block(damaged));
    }
    CHECK(!read_block(std::array<std::uint8_t, PORT_RANDOMIZER_BLOCK_SIZE>{}));
    List forged = list;
    forged.changes.assign(2000, list.changes[0]);
    CHECK(!write_block(forged, block));
}

void changes_go_only_where_the_disc_item_is() {
    const List list{{}, {{3, 2, 49, 106}, {3, 4, 49, 106}, {3, 7, 49, 106}, {3, 0xFFFFFF, 49, 106}, {4, 0, 49, 106}}};
    std::array<std::uint8_t, 8> file{0, 0, 49, 0, 50, 0, 0, 49};
    CHECK(apply(list, 3, file) == 3); // (another item there, over the end, far past it)
    CHECK((file == std::array<std::uint8_t, 8>{0, 0, 106, 0, 50, 0, 0, 49}));
    CHECK(apply(list, 3, {}) == 4);
}

} // namespace

int main(int argc, char **argv) {
    const int seeds = argc > 1 ? std::atoi(argv[1]) : 8;
    a_stone_spent_on_the_wrong_room();
    nothing_counted_on_past_a_fall();
    a_key_is_not_put_behind_itself();
    the_table_is_whole();
    the_list_comes_back_as_saved();
    changes_go_only_where_the_disc_item_is();
    the_disc_can_be_finished();
    every_seed_can_be_finished(Pools{}, seeds);
    every_seed_can_be_finished(Pools{.idol = true}, seeds);
    every_seed_can_be_finished(Pools{.containers = false, .creatures = false, .shops = false}, seeds);
    every_seed_can_be_finished(Pools{.ground = false, .containers = false, .creatures = true, .shops = false}, 3);
    every_seed_can_be_finished(Pools{.ground = false, .containers = false, .creatures = false, .shops = true}, 3);
    return 0;
}
