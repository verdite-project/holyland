// port/include/port/randomizer.h over the shuffler and the disc.
#include "port/randomizer.h"
#include "list.hpp"
#include "shuffle.hpp"

extern "C" {
#include "port/platform.h"
}

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace port::randomizer;

// Every item model. In the program's image, because the game's packets name what they send by an address only game memory
// and the image have (port/include/port/host.h)
constexpr std::size_t kModelAlign = 64;
constexpr std::size_t kModelBytes = 0xD00000;
alignas(kModelAlign) std::uint8_t model_bytes[kModelBytes];

struct Loaded {
    std::uint16_t kind;
    std::uint8_t *model;
};

struct Prepared {
    PortRandomizerOptions options;
    Placement placement;
    int save;
};

struct State {
    bool at_title = false;
    std::optional<Prepared> prepared;
    int unwritten_save = -1;
    std::optional<List> list;
    std::array<std::uint8_t, 4> used_sum{}; // the end of the block `list` is from
    std::vector<Loaded> models;
    bool models_read = false;
};

State &state() {
    static State the_state;
    return the_state;
}

Pools pools_of(const PortRandomizerOptions &o) {
    return {.ground = o.ground != 0, .containers = o.containers != 0, .creatures = o.creatures != 0, .shops = o.shops != 0, .idol = o.idol != 0};
}

void roll_seed(char (&seed)[PORT_RANDOMIZER_SEED_SIZE]) {
    constexpr std::string_view kSigns = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // (none that look alike)
    constexpr std::size_t kLength = 10;
    std::random_device device;
    for (std::size_t i = 0; i < kLength; i++)
        seed[i] = kSigns[device() % kSigns.size()];
    seed[kLength] = 0;
}

// `size` bytes of a member of KF4.DAT; false when it has no such bytes
bool read_member(std::uint32_t lsn, std::uint32_t member_size, std::uint32_t offset, std::span<std::uint8_t> to) {
    if (offset > member_size || to.size() > member_size - offset)
        return false;
    const std::uint32_t first = offset / DISC_SECTOR_SIZE, skip = offset % DISC_SECTOR_SIZE;
    std::vector<std::uint8_t> sectors((skip + to.size() + DISC_SECTOR_SIZE - 1) / DISC_SECTOR_SIZE * DISC_SECTOR_SIZE);
    if (!port_disc_read(lsn + first, static_cast<std::uint32_t>(sectors.size() / DISC_SECTOR_SIZE), sectors.data()))
        return false;
    std::copy_n(sectors.begin() + skip, to.size(), to.begin());
    return true;
}

std::uint32_t word_at(const std::uint8_t *bytes) {
    std::uint32_t word;
    std::memcpy(&word, bytes, sizeof(word));
    return word;
}

// A model that is not where it should be (a mod's map) is left out: its item is then not seen in maps without it
void read_models() {
    State &s = state();
    if (std::exchange(s.models_read, true))
        return;
    std::size_t at = 0;
    int missing = 0;
    for (const ItemModel &row : item_models()) {
        char name[16];
        std::uint32_t lsn = 0, size = 0;
        std::snprintf(name, sizeof(name), "%03d.map", row.map);
        const bool fits = row.size <= kModelBytes - at;
        const std::span<std::uint8_t> to(model_bytes + at, fits ? row.size : 0);
        if (!fits || !port_disc_find_member(name, &lsn, &size) || !read_member(lsn, size, row.offset, to) || row.size < 8 ||
            word_at(to.data()) > row.size - 4 || word_at(to.data()) + word_at(to.data() + word_at(to.data())) != row.size) {
            missing++;
            continue;
        }
        s.models.push_back({row.kind, to.data()});
        at += (row.size + kModelAlign - 1) / kModelAlign * kModelAlign;
    }
    port_event("randomizer: %zu item models read, %d not where they should be", s.models.size(), missing);
}

} // namespace

int port_randomizer_create(const PortRandomizerOptions *options, int save) {
    State &s = state();
    PortRandomizerOptions chosen = *options;
    chosen.seed[PORT_RANDOMIZER_SEED_SIZE - 1] = 0;
    if (chosen.seed[0] == 0)
        roll_seed(chosen.seed);
    auto placement = shuffle(world(), pools_of(chosen), seed_number(chosen.seed));
    if (!placement) {
        port_event("randomizer: no placement for seed \"%s\"", chosen.seed);
        return 0;
    }
    s.prepared = Prepared{chosen, std::move(*placement), save};
    return 1;
}

int port_randomizer_can_create(void) { return state().at_title; }

int port_randomizer_title(void) {
    State &s = state();
    s.at_title = true;
    return s.prepared.has_value();
}

void port_randomizer_title_left(void) { state().at_title = false; }

int port_randomizer_take_save(void) { return std::exchange(state().unwritten_save, -1); }

void port_randomizer_new_game(uint8_t block[PORT_RANDOMIZER_BLOCK_SIZE], uint8_t *const stock[PORT_RANDOMIZER_SHOPS],
                              uint8_t *carried) {
    State &s = state();
    const Block out(block, PORT_RANDOMIZER_BLOCK_SIZE);
    std::ranges::fill(out, std::uint8_t{0});
    s.at_title = false;
    s.unwritten_save = -1;
    if (const char *seed = std::getenv("KF4_RANDOMIZE"); seed != nullptr && !s.prepared) { // (for tests: every new game)
        PortRandomizerOptions all{1, 1, 1, 1, 1, 1, 20, ""};
        std::snprintf(all.seed, sizeof(all.seed), "%s", seed);
        port_randomizer_create(&all, 0);
    }
    const auto prepared = std::exchange(s.prepared, std::nullopt);
    if (!prepared)
        return;
    const auto &[options, placement, save] = *prepared;
    const World &w = world();
    if (!write_block({options, changes_of(w, placement)}, out)) {
        port_event("randomizer: the list does not fit its block; a normal game");
        return;
    }
    s.unwritten_save = save;
    const auto shop_of = [&](const Place &place) { return stock[w.numbers_of(place)[0].map - 1]; };
    for (const Place &place : w.places)
        if (place.kind == PlaceKind::Shop)
            shop_of(place)[place.item] = 0;
    for (std::size_t i = 0; i < w.places.size(); i++)
        if (w.places[i].kind == PlaceKind::Shop)
            shop_of(w.places[i])[placement.items[i]] = 1;
    for (const ItemId item : w.starting_items)
        carried[item] = 0;
    for (const ItemId item : placement.carried)
        carried[item] = 1;
    if (std::getenv("KF4_RANDOMIZE_LIST") != nullptr) // (for tests: what is where)
        for (std::size_t i = 0; i < w.places.size(); i++)
            if (w.numbers_of(w.places[i]).size() != 0)
                port_event("randomizer: map %03d at 0x%X: item %d, was %d", w.numbers_of(w.places[i])[0].map,
                           static_cast<unsigned>(w.numbers_of(w.places[i])[0].offset), placement.items[i], w.places[i].item);
}

int port_randomizer_use(const uint8_t block[PORT_RANDOMIZER_BLOCK_SIZE]) {
    State &s = state();
    const ConstBlock in(block, PORT_RANDOMIZER_BLOCK_SIZE);
    s.at_title = false;
    if (std::ranges::equal(s.used_sum, in.last<4>()))
        return 1;
    std::ranges::copy(in.last<4>(), s.used_sum.begin());
    s.list = read_block(in);
    if (!s.list)
        return std::ranges::all_of(in, [](std::uint8_t byte) { return byte == 0; });
    port_event("randomizer: seed \"%s\", %zu changes", s.list->options.seed, s.list->changes.size());
    read_models();
    return 1;
}

const PortRandomizerOptions *port_randomizer_current(void) {
    const State &s = state();
    return s.list ? &s.list->options : nullptr;
}

void port_randomizer_map_read(int map, uint8_t *file, size_t size) {
    const State &s = state();
    if (!s.list)
        return;
    const int strangers = apply(*s.list, map, {file, size});
    if (strangers != 0)
        port_event("randomizer: map %03d: %d changes left out, the map is not the disc's", map, strangers);
}

int port_randomizer_model(int kind, char **model, char **texture) {
    const State &s = state();
    if (!s.list)
        return 0;
    for (const StandIn &row : stand_ins())
        if (row.kind == kind)
            kind = row.seen;
    const auto at = std::ranges::find_if(s.models, [&](const Loaded &loaded) { return loaded.kind == kind; });
    if (at == s.models.end())
        return 0;
    *model = reinterpret_cast<char *>(at->model);
    *texture = reinterpret_cast<char *>(at->model + word_at(at->model));
    return 1;
}
