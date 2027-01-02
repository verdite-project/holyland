#include "shuffle.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <utility>

namespace port::randomizer {
namespace {

constexpr int kTries = 400;
constexpr ItemId kFirstGear = 150; // (ITEM_WEAPON_FIRST: the player can have only one of each from here on)

using ItemCounts = std::array<std::uint16_t, kItemCount>;
using SpendSet = std::uint64_t; // a bit for each row of World::spends

// The same numbers on every computer, which the standard library's distributions do not promise (splitmix64)
class Dice {
public:
    explicit Dice(std::uint64_t seed) : state_(seed) {}
    std::uint64_t roll() {
        std::uint64_t z = state_ += 0x9E3779B97F4A7C15u;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
        return z ^ (z >> 31);
    }
    std::size_t below(std::size_t count) { return static_cast<std::size_t>(roll() % count); }
    template <typename T> void mix(std::vector<T> &all) {
        for (std::size_t i = all.size(); i > 1; i--)
            std::swap(all[i - 1], all[below(i)]);
    }

private:
    std::uint64_t state_;
};

bool contains(std::span<const ItemId> items, ItemId item) { return std::ranges::find(items, item) != items.end(); }

// What of the world the items at hand open. An item some place holds is at hand once the player can stand there and get
// back to the start of the game from it: what lies past a fall with no way out is not counted on
class Explorer {
public:
    explicit Explorer(const World &world)
        : world_(world), regions_(static_cast<std::size_t>(world.region_count)), home_(regions_.size()) {
        for (std::size_t i = 0; i < world.spends.size(); i++)
            uses_[world.spends[i].item] |= SpendSet{1} << i;
        std::array<int, kItemCount> needs_taking{};
        for (std::size_t n = 0; n < world.needs.size(); n++) {
            SpendSet here = 0;
            for (const Part &part : world.parts_of(static_cast<int>(n)))
                if (part.kind == PartKind::Spend)
                    here |= SpendSet{1} << part.value;
            for (int item = 0; item < kItemCount; item++)
                needs_taking[static_cast<std::size_t>(item)] += (here & uses_[static_cast<std::size_t>(item)]) != 0;
        }
        for (std::size_t item = 0; item < kItemCount; item++)
            if (needs_taking[item] > 1)
                contested_ |= uses_[item];
    }

    // The spends whose item more than one spot wants: where the player's choice matters
    SpendSet contested() const { return contested_; }

    // `items`: by place, 0 where nothing is known to be. `spent`: the contested spends the player has made; with
    // `careful`, those that come free whatever was spent first are added to them
    void explore(std::span<const ItemId> items, const ItemCounts &at_hand, SpendSet spent, bool careful) {
        std::ranges::fill(regions_, std::uint8_t{0});
        taken_.assign(items.size(), 0);
        counts_ = at_hand;
        spent_ = spent;
        regions_[0] = 1;
        for (bool more = true; more;) {
            more = flood();
            find_home();
            for (std::size_t i = 0; i < items.size(); i++)
                if (!taken_[i] && items[i] != 0 && can_take(world_.places[i])) {
                    taken_[i] = 1;
                    counts_[items[i]]++;
                    more = true;
                }
            if (careful)
                more |= spend_what_is_safe();
        }
    }

    bool can_take(const Place &place) const { return home_[place.region] && met(place.need); }
    bool finished() const { return met(world_.goal_need); }
    const std::vector<std::uint8_t> &taken() const { return taken_; }

    // The contested spends the player could make now
    SpendSet choices() const {
        const SpendSet live = live_uses();
        SpendSet out = 0;
        for (SpendSet left = live & contested_ & ~spent_; left != 0; left &= left - 1) {
            const ItemId item = world_.spends[static_cast<std::size_t>(std::countr_zero(left))].item;
            if (counts_[item] > std::popcount(spent_ & uses_[item]))
                out |= left & -left;
        }
        return out;
    }

private:
    bool met(int need) const {
        return std::ranges::all_of(world_.parts_of(need), [this](const Part &part) { return met(part); });
    }
    bool met(const Part &part) const {
        switch (part.kind) {
        case PartKind::Never:
            return false;
        case PartKind::Item:
            return counts_[part.value] != 0;
        case PartKind::Region:
            return regions_[part.value] != 0;
        case PartKind::Spend: {
            const ItemId item = world_.spends[part.value].item;
            if (contested_ >> part.value & 1)
                return spent_ >> part.value & 1;
            return counts_[item] >= std::popcount(uses_[item]);
        }
        }
        return false;
    }

    bool flood() {
        bool any = false;
        for (bool more = true; more;) {
            more = false;
            for (const Way &way : world_.ways)
                if (regions_[way.from] && !regions_[way.to] && met(way.need))
                    regions_[way.to] = more = any = true;
        }
        return any;
    }

    void find_home() {
        std::ranges::fill(home_, std::uint8_t{0});
        home_[0] = 1;
        for (bool more = true; more;) {
            more = false;
            for (const Way &way : world_.ways)
                if (home_[way.to] && !home_[way.from] && regions_[way.from] && way.to < world_.first_spot && met(way.need))
                    home_[way.from] = more = true;
        }
        for (const Way &way : world_.ways)
            if (way.to >= world_.first_spot && home_[way.from])
                home_[way.to] = 1;
    }

    // The spends at spots the player can come to, made or not
    SpendSet live_uses() const {
        SpendSet live = 0;
        const auto add = [&](int need) {
            SpendSet here = 0;
            for (const Part &part : world_.parts_of(need)) {
                if (part.kind == PartKind::Spend)
                    here |= SpendSet{1} << part.value;
                else if (!met(part))
                    return;
            }
            live |= here;
        };
        for (const Way &way : world_.ways)
            if (regions_[way.from])
                add(way.need);
        for (const std::uint16_t sink : world_.sinks)
            add(sink);
        return live;
    }

    // With as many of an item as all the spots within reach take, each of them gets one however they are spent
    bool spend_what_is_safe() {
        const SpendSet live = live_uses() & contested_ & ~spent_;
        bool any = false;
        for (std::size_t item = 0; item < kItemCount; item++) {
            const SpendSet mine = (live | spent_) & uses_[item];
            if ((live & uses_[item]) != 0 && counts_[item] >= std::popcount(mine)) {
                spent_ |= mine;
                any = true;
            }
        }
        return any;
    }

    const World &world_;
    std::vector<std::uint8_t> regions_, home_, taken_;
    ItemCounts counts_{};
    std::array<SpendSet, kItemCount> uses_{};
    SpendSet contested_ = 0, spent_ = 0;
};

ItemCounts count(std::span<const ItemId> items) {
    ItemCounts counts{};
    for (const ItemId item : items)
        counts[item]++;
    return counts;
}

enum class Ending { Possible, Certain };

// Plays through every choice of what to spend where
bool ending_is(Ending wanted, const World &world, const Placement &placement) {
    Explorer explorer(world);
    const ItemCounts carried = count(placement.carried);
    std::vector<SpendSet> waiting{0}, seen{0};
    while (!waiting.empty()) {
        const SpendSet spent = waiting.back();
        waiting.pop_back();
        explorer.explore(placement.items, carried, spent, false);
        if (explorer.finished()) {
            if (wanted == Ending::Possible)
                return true;
            continue;
        }
        const SpendSet choices = explorer.choices();
        if (choices == 0 && wanted == Ending::Certain)
            return false;
        for (SpendSet left = choices; left != 0; left &= left - 1) {
            const SpendSet next = spent | (left & -left);
            const auto at = std::ranges::lower_bound(seen, next);
            if (at == seen.end() || *at != next) {
                seen.insert(at, next);
                waiting.push_back(next);
            }
        }
    }
    return wanted == Ending::Certain;
}

// One try at a placement
class Filling {
public:
    Filling(const World &world, const Pools &pools, Dice &dice)
        : world_(world), dice_(dice), explorer_(world), out_(as_on_disc(world)) {
        for (std::size_t i = 0; i < world.places.size(); i++) {
            const Place &place = world.places[i];
            if (!pools.has(place.kind))
                continue;
            open_.push_back(i);
            (opens_something(place.item) ? keys_ : rest_).push_back(place.item);
            if (place.kind == PlaceKind::Creature)
                from_creatures_.push_back(place.item);
            out_.items[i] = 0;
        }
        if (pools.idol) {
            keys_.insert(keys_.end(), out_.carried.begin(), out_.carried.end());
            out_.carried.clear();
        }
        dice_.mix(keys_);
        dice_.mix(rest_);
        dice_.mix(open_);
    }

    std::optional<Placement> fill() {
        if (!place_keys() || !place_rest())
            return std::nullopt;
        return std::move(out_);
    }

private:
    bool opens_something(ItemId item) const {
        return std::ranges::any_of(world_.parts, [&](const Part &part) {
            return (part.kind == PartKind::Item && part.value == item) ||
                   (part.kind == PartKind::Spend && world_.spends[part.value].item == item);
        });
    }

    // Each where the player can come with the others still to be placed, so that none ends up behind itself
    bool place_keys() {
        while (!keys_.empty()) {
            const ItemId key = keys_.back();
            keys_.pop_back();
            ItemCounts at_hand = count(out_.carried);
            for (const ItemId other : keys_)
                at_hand[other]++;
            explorer_.explore(out_.items, at_hand, 0, true);
            auto at = find_open([&](const Place &p) {
                return (p.kind == PlaceKind::Ground || p.kind == PlaceKind::Chest) && explorer_.can_take(p);
            });
            if (at == open_.end()) // (only what breaks or dies is shuffled, say)
                at = find_open([&](const Place &p) { return p.kind != PlaceKind::Shop && explorer_.can_take(p); });
            if (at == open_.end())
                return false;
            out_.items[*at] = key;
            open_.erase(at);
        }
        return true;
    }

    // (open_ is in a random order, so the first that will do is a random one)
    template <typename Will> std::vector<std::size_t>::iterator find_open(Will will) {
        return std::ranges::find_if(open_, [&](std::size_t i) { return will(world_.places[i]); });
    }

    bool place_rest() {
        const auto one_only = [&](ItemId item) { return item >= kFirstGear || contains(world_.single, item); };
        const auto no_model = [&](ItemId item) { return contains(world_.no_model, item); };
        while (rest_.size() > open_.size()) { // (the idol took a place: the player starts with what has none)
            const auto at = std::ranges::find_if_not(rest_, no_model);
            if (at == rest_.end())
                return false;
            out_.carried.push_back(*at);
            rest_.erase(at);
        }
        // what can't lie about goes to the shops first, and only gear goes there
        std::ranges::stable_partition(rest_, [&](ItemId item) { return !no_model(item); });
        fill_kind(PlaceKind::Shop, [](ItemId item) { return item >= kFirstGear; });
        // a creature can come back and drop its item again, so it gets what there is only one of, or what one had
        fill_kind(PlaceKind::Creature, [&](ItemId item) { return one_only(item) || contains(from_creatures_, item); });
        for (const std::size_t i : open_) {
            if (rest_.empty() || no_model(rest_.back()))
                return false;
            out_.items[i] = rest_.back();
            rest_.pop_back();
        }
        return true;
    }

    // Fills the open places of a kind from the back of rest_, as far as it has items that fit
    template <typename Fits> void fill_kind(PlaceKind kind, Fits fits) {
        std::erase_if(open_, [&](std::size_t i) {
            if (world_.places[i].kind != kind)
                return false;
            const auto at = std::find_if(rest_.rbegin(), rest_.rend(), fits);
            if (at == rest_.rend())
                return false;
            out_.items[i] = *at;
            rest_.erase(std::next(at).base());
            return true;
        });
    }

    const World &world_;
    Dice &dice_;
    Explorer explorer_;
    Placement out_;
    std::vector<std::size_t> open_; // places still without an item
    std::vector<ItemId> keys_, rest_, from_creatures_;
};

} // namespace

bool Pools::has(PlaceKind kind) const {
    switch (kind) {
    case PlaceKind::Ground:
        return ground;
    case PlaceKind::Chest:
    case PlaceKind::Container:
        return containers;
    case PlaceKind::Creature:
        return creatures;
    case PlaceKind::Shop:
        return shops;
    case PlaceKind::Kept:
        break;
    }
    return false;
}

Placement as_on_disc(const World &world) {
    Placement out;
    for (const Place &place : world.places)
        out.items.push_back(place.item);
    out.carried.assign(world.starting_items.begin(), world.starting_items.end());
    return out;
}

std::optional<Placement> shuffle(const World &world, const Pools &pools, std::uint64_t seed) {
    Dice dice(seed);
    for (int i = 0; i < kTries; i++) {
        std::optional<Placement> found = Filling(world, pools, dice).fill();
        if (found && can_finish(world, *found) && never_stuck(world, *found))
            return found;
    }
    return std::nullopt;
}

bool can_finish(const World &world, const Placement &placement) { return ending_is(Ending::Possible, world, placement); }

bool never_stuck(const World &world, const Placement &placement) { return ending_is(Ending::Certain, world, placement); }

std::vector<std::vector<int>> steps(const World &world, const Placement &placement) {
    std::vector<std::vector<int>> out;
    Explorer explorer(world);
    std::vector<ItemId> known(placement.items.size(), 0);
    std::vector<std::uint8_t> listed(placement.items.size(), 0);
    for (;;) {
        explorer.explore(known, count(placement.carried), 0, true);
        std::vector<int> step;
        for (std::size_t i = 0; i < listed.size(); i++)
            if (!listed[i] && explorer.can_take(world.places[i]))
                step.push_back(static_cast<int>(i));
        if (step.empty())
            return out;
        for (const int i : step) {
            listed[static_cast<std::size_t>(i)] = 1;
            known[static_cast<std::size_t>(i)] = placement.items[static_cast<std::size_t>(i)];
        }
        out.push_back(std::move(step));
    }
}

} // namespace port::randomizer
