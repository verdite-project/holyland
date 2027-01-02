#include "list.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace port::randomizer {
namespace {

constexpr std::array<std::uint8_t, 4> kMagic{'H', 'L', 'R', '1'};
constexpr std::size_t kCountAt = 4, kPoolsAt = 6, kWandsAt = 7, kRewardAt = 8, kSeedAt = 12;
constexpr std::size_t kChangesAt = kSeedAt + PORT_RANDOMIZER_SEED_SIZE, kChangeSize = 8;
constexpr std::size_t kSumAt = PORT_RANDOMIZER_BLOCK_SIZE - 4;
constexpr std::size_t kMostChanges = (kSumAt - kChangesAt) / kChangeSize;
constexpr int kLeastReward = 10, kMostReward = 30;

template <typename T> void put(std::span<std::uint8_t> to, std::size_t at, T value) {
    for (std::size_t i = 0; i < sizeof(T); i++)
        to[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

template <typename T> T get(std::span<const std::uint8_t> from, std::size_t at) {
    T value = 0;
    for (std::size_t i = 0; i < sizeof(T); i++)
        value = static_cast<T>(value | static_cast<T>(from[at + i]) << (8 * i));
    return value;
}

std::uint32_t sum(std::span<const std::uint8_t> bytes) {
    std::uint32_t hash = 0x811C9DC5u;
    for (const std::uint8_t byte : bytes)
        hash = (hash ^ byte) * 0x01000193u;
    return hash;
}

} // namespace

std::uint64_t seed_number(std::string_view text) {
    std::uint64_t hash = 0xCBF29CE484222325u; // (FNV-1a)
    for (const char c : text)
        hash = (hash ^ static_cast<std::uint8_t>(c)) * 0x100000001B3u;
    return hash;
}

std::vector<Change> changes_of(const World &world, const Placement &placement) {
    std::vector<Change> out;
    for (std::size_t i = 0; i < world.places.size(); i++) {
        const Place &place = world.places[i];
        if (place.kind == PlaceKind::Shop || placement.items[i] == place.item)
            continue;
        for (const ItemNumber &number : world.numbers_of(place))
            out.push_back({static_cast<std::uint8_t>(number.map), number.offset, place.item, placement.items[i]});
    }
    return out;
}

bool write_block(const List &list, Block out) {
    std::ranges::fill(out, std::uint8_t{0});
    if (list.changes.size() > kMostChanges)
        return false;
    const PortRandomizerOptions &o = list.options;
    std::ranges::copy(kMagic, out.begin());
    put(out, kCountAt, static_cast<std::uint16_t>(list.changes.size()));
    out[kPoolsAt] = static_cast<std::uint8_t>((o.ground != 0) | (o.containers != 0) << 1 | (o.creatures != 0) << 2 |
                                              (o.shops != 0) << 3 | (o.idol != 0) << 4);
    out[kWandsAt] = o.wands_anywhere != 0;
    out[kRewardAt] = o.reward_tenths;
    std::memcpy(out.data() + kSeedAt, o.seed, strnlen(o.seed, PORT_RANDOMIZER_SEED_SIZE - 1));
    std::size_t at = kChangesAt;
    for (const Change &change : list.changes) {
        put(out, at, static_cast<std::uint32_t>(change.map) << 24 | change.offset);
        put(out, at + 4, change.from);
        put(out, at + 6, change.to);
        at += kChangeSize;
    }
    put(out, kSumAt, sum(out.first<kSumAt>()));
    return true;
}

std::optional<List> read_block(ConstBlock in) {
    const std::size_t count = get<std::uint16_t>(in, kCountAt);
    if (!std::ranges::equal(kMagic, in.first<4>()) || count > kMostChanges || get<std::uint32_t>(in, kSumAt) != sum(in.first<kSumAt>()))
        return std::nullopt;
    List list;
    PortRandomizerOptions &o = list.options;
    const std::uint8_t pools = in[kPoolsAt];
    o.ground = pools & 1;
    o.containers = pools >> 1 & 1;
    o.creatures = pools >> 2 & 1;
    o.shops = pools >> 3 & 1;
    o.idol = pools >> 4 & 1;
    o.wands_anywhere = in[kWandsAt] != 0;
    o.reward_tenths = static_cast<std::uint8_t>(std::clamp<int>(in[kRewardAt], kLeastReward, kMostReward));
    for (std::size_t i = 0; i + 1 < PORT_RANDOMIZER_SEED_SIZE && in[kSeedAt + i] >= ' ' && in[kSeedAt + i] <= '~'; i++)
        o.seed[i] = static_cast<char>(in[kSeedAt + i]);
    for (std::size_t i = 0; i < count; i++) {
        const std::size_t at = kChangesAt + i * kChangeSize;
        const auto where = get<std::uint32_t>(in, at);
        const Change change{static_cast<std::uint8_t>(where >> 24), where & 0xFFFFFFu, get<std::uint16_t>(in, at + 4),
                            get<std::uint16_t>(in, at + 6)};
        if (change.from == 0 || change.from >= kItemCount || change.to == 0 || change.to >= kItemCount)
            return std::nullopt;
        list.changes.push_back(change);
    }
    return list;
}

int apply(const List &list, int map, std::span<std::uint8_t> file) {
    int strangers = 0;
    for (const Change &change : list.changes) {
        if (change.map != map)
            continue;
        if (file.size() < 2 || change.offset > file.size() - 2 || get<std::uint16_t>(file, change.offset) != change.from)
            strangers++;
        else
            put(file, change.offset, change.to);
    }
    return strangers;
}

} // namespace port::randomizer
