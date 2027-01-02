// (coop_world.hpp) A run: the region (its top bit: to add, a guest's to a sum), the offset and length (16 bits each), the bytes.
#include "coop_world.hpp"

#include "coop_bytes.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>

namespace port::coop {
namespace {

constexpr std::uint8_t added_bit = 0x80;
constexpr std::size_t run_head = 5;
constexpr std::size_t same_bytes_joined = 4; // a gap this short costs less inside a run than a new run's head
constexpr std::size_t dropped_bytes = 0x14, trigger_bytes = 4, total_bytes = 4, gear_bytes = 0x22;

bool adds_up(RegionKind kind) {
    return kind == RegionKind::counts || kind == RegionKind::totals;
}

// What a run of a region begins and ends at a multiple of
std::size_t whole(RegionKind kind) {
    return kind == RegionKind::totals ? total_bytes : 1;
}

std::uint32_t read_total(std::span<const std::uint8_t> bytes, std::size_t at) {
    return bytes[at] | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
           static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

void write_total(std::span<std::uint8_t> bytes, std::size_t at, std::uint32_t value) {
    for (std::size_t i = 0; i < total_bytes; ++i)
        bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// `change` added to what is there, which stays in the kind's range; both of the run's length
void add(RegionKind kind, std::span<std::uint8_t> to, std::span<const std::uint8_t> change) {
    if (kind == RegionKind::totals) {
        for (std::size_t at = 0; at < to.size(); at += total_bytes) {
            const std::int64_t sum = std::int64_t{read_total(to, at)} + static_cast<std::int32_t>(read_total(change, at));
            write_total(to, at, static_cast<std::uint32_t>(std::clamp<std::int64_t>(sum, 0, total_most)));
        }
        return;
    }
    for (std::size_t i = 0; i < to.size(); ++i)
        to[i] = static_cast<std::uint8_t>(std::clamp(to[i] + static_cast<std::int8_t>(change[i]), 0, count_most));
}

// What makes `now` of `told`, for add(); in `now`'s place
void subtract(RegionKind kind, std::span<std::uint8_t> now, std::span<const std::uint8_t> told) {
    if (kind == RegionKind::totals) {
        for (std::size_t at = 0; at < now.size(); at += total_bytes)
            write_total(now, at, read_total(now, at) - read_total(told, at));
        return;
    }
    for (std::size_t i = 0; i < now.size(); ++i)
        now[i] = static_cast<std::uint8_t>(now[i] - told[i]);
}

std::uint16_t half(std::span<const std::uint8_t> bytes, std::size_t at) {
    return static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8);
}

bool dropped_valid(std::span<const std::uint8_t> record) {
    return record[0x0E] <= 1 && half(record, 0x0C) < items_all;
}

bool total_valid(std::span<const std::uint8_t> total) {
    return read_total(total, 0) <= static_cast<std::uint32_t>(total_most);
}

// (the game looks a weapon's strength up by its level, and a hundredth is the most a thing is whole by)
bool gear_valid(std::span<const std::uint8_t> record) {
    return record[0x12] <= 100 && record[0x14] <= 2;
}

bool trigger_valid(std::span<const std::uint8_t> record) {
    return record[0] < 0x80 && half(record, 2) < items_carried;
}

template <class Valid> bool each_valid(std::span<const std::uint8_t> bytes, std::size_t size, Valid valid) {
    if (bytes.size() % size != 0)
        return false;
    for (std::size_t at = 0; at < bytes.size(); at += size)
        if (!valid(bytes.subspan(at, size)))
            return false;
    return true;
}

void put_run(ByteWriter &out, std::size_t region, bool added, std::size_t offset, std::span<const std::uint8_t> bytes) {
    out.u8(static_cast<std::uint8_t>(region | (added ? added_bit : 0)));
    out.u16(static_cast<std::uint16_t>(offset));
    out.u16(static_cast<std::uint16_t>(bytes.size()));
    out.raw(bytes);
}

// The next stretch at or after `from` where the two differ, short gaps taken in; its end is `from` when there is none
struct Stretch {
    std::size_t first, end;
};
Stretch next_change(std::span<const std::uint8_t> now, std::span<const std::uint8_t> told, std::size_t from) {
    std::size_t first = from;
    while (first < now.size() && now[first] == told[first])
        ++first;
    if (first == now.size())
        return {from, from};
    std::size_t end = first + 1;
    for (std::size_t at = end; at < now.size() && at - end < same_bytes_joined; ++at)
        if (now[at] != told[at])
            end = at + 1;
    return {first, end};
}

} // namespace

bool region_valid(RegionKind kind, std::span<const std::uint8_t> bytes) {
    switch (kind) {
    case RegionKind::state: return true;
    case RegionKind::counts: return std::ranges::all_of(bytes, [](std::uint8_t count) { return count <= count_most; });
    case RegionKind::dropped_items: return each_valid(bytes, dropped_bytes, dropped_valid);
    case RegionKind::trigger_items: return each_valid(bytes, trigger_bytes, trigger_valid);
    case RegionKind::totals: return each_valid(bytes, total_bytes, total_valid);
    case RegionKind::spell_levels: return std::ranges::all_of(bytes, [](std::uint8_t level) { return level <= 3; });
    case RegionKind::gear: return each_valid(bytes, gear_bytes, gear_valid);
    }
    return false;
}

SharedWorld::SharedWorld(Side side, std::vector<Region> regions) : side_(side), regions_(std::move(regions)) {
    if (regions_.size() > regions_most)
        throw std::invalid_argument("too many regions");
    for (const Region &region : regions_) {
        if (region.bytes.size() > region_bytes_most)
            throw std::invalid_argument("a region too large");
        told_.emplace_back(region.bytes.begin(), region.bytes.end());
    }
}

void SharedWorld::forget_changes() {
    for (std::size_t i = 0; i < regions_.size(); ++i)
        std::ranges::copy(regions_[i].bytes, told_[i].begin());
}

std::vector<std::uint8_t> SharedWorld::changes(std::size_t most) {
    ByteWriter out;
    std::size_t written = 0;
    for (std::size_t region = 0; region < regions_.size(); ++region) {
        const auto now = regions_[region].bytes;
        auto &told = told_[region];
        const RegionKind kind = regions_[region].kind;
        const bool adds = adds_up(kind) && side_ == Side::guest;
        const std::size_t step = whole(kind);
        for (std::size_t from = 0; written + run_head + step <= most;) {
            Stretch change = next_change(now, told, from);
            if (change.end == from)
                break;
            change.first -= change.first % step;
            change.end += (step - change.end % step) % step;
            const std::size_t room = most - written - run_head;
            const std::size_t length = std::min(change.end - change.first, room - room % step);
            std::vector<std::uint8_t> bytes(now.begin() + change.first, now.begin() + change.first + length);
            if (adds)
                subtract(kind, bytes, std::span(told).subspan(change.first, length));
            put_run(out, region, adds, change.first, bytes);
            std::copy_n(now.begin() + change.first, length, told.begin() + change.first);
            written += run_head + length;
            from = change.first + length;
        }
    }
    return out.take();
}

std::vector<std::vector<std::uint8_t>> SharedWorld::everything(std::size_t most) const {
    std::vector<std::vector<std::uint8_t>> messages;
    // (records whole: each message is checked by itself)
    const std::size_t records = std::lcm(std::lcm(dropped_bytes, trigger_bytes), gear_bytes);
    const std::size_t piece = (most - run_head) / records * records;
    for (std::size_t region = 0; region < regions_.size(); ++region)
        for (std::size_t at = 0; at < regions_[region].bytes.size(); at += piece) {
            ByteWriter out;
            const auto bytes = regions_[region].bytes.subspan(at);
            put_run(out, region, false, at, bytes.first(std::min(piece, bytes.size())));
            messages.push_back(out.take());
        }
    return messages;
}

std::optional<std::vector<SharedWorld::Run>> SharedWorld::read_runs(std::span<const std::uint8_t> bytes) const {
    ByteReader in(bytes);
    std::vector<Run> runs;
    while (in.left() > 0) {
        Run run;
        const std::uint8_t named = in.u8();
        run.region = named & ~added_bit;
        run.added = (named & added_bit) != 0;
        run.offset = in.u16();
        run.bytes = in.raw(in.u16());
        if (!in.ok() || run.bytes.empty() || run.region >= regions_.size() ||
            (run.added && !adds_up(regions_[run.region].kind)) ||
            run.offset % whole(regions_[run.region].kind) != 0 || run.bytes.size() % whole(regions_[run.region].kind) != 0 ||
            run.offset + run.bytes.size() > regions_[run.region].bytes.size())
            return std::nullopt;
        runs.push_back(run);
    }
    if (!in.done() || runs.empty())
        return std::nullopt;
    return runs;
}

// Whether one of this machine's own runs puts the byte `at` of a region that `run` puts too
bool SharedWorld::told_since(const std::vector<Run> &own, const Run &run, std::size_t at) {
    return std::ranges::any_of(own, [&](const Run &each) {
        return !each.added && each.region == run.region && at >= each.offset && at < each.offset + each.bytes.size();
    });
}

// A sum from the other side, put in both copies
void SharedWorld::put_sum(const Run &run, const std::vector<Run> &own, Copies &copies) const {
    const RegionKind kind = regions_[run.region].kind;
    const auto now = std::span(copies.now).subspan(run.offset, run.bytes.size());
    if (side_ == Side::host) {
        add(kind, now, run.bytes); // (not told yet: everyone hears what it came to, who told it too)
        return;
    }
    const auto told = std::span(copies.told).subspan(run.offset, run.bytes.size());
    std::vector<std::uint8_t> not_told(now.begin(), now.end());
    subtract(kind, not_told, told);
    std::ranges::copy(run.bytes, told.begin());
    for (const Run &each : own) {
        const std::size_t first = std::max(each.offset, run.offset);
        const std::size_t end = std::min(each.offset + each.bytes.size(), run.offset + run.bytes.size());
        if (each.added && each.region == run.region && first < end)
            add(kind, told.subspan(first - run.offset, end - first), each.bytes.subspan(first - each.offset, end - first));
    }
    std::ranges::copy(told, now.begin());
    add(kind, now, not_told);
}

bool SharedWorld::accept(std::span<const std::uint8_t> bytes, const std::deque<std::vector<std::uint8_t>> &untaken) {
    const auto runs = read_runs(bytes);
    if (!runs)
        return false;
    for (const Run &run : *runs) {
        const RegionKind kind = regions_[run.region].kind;
        if (adds_up(kind) && (run.added != (side_ == Side::host) || (!run.added && !region_valid(kind, run.bytes))))
            return false;
    }
    std::vector<Run> own;
    for (const auto &each : untaken)
        if (const auto mine = read_runs(each))
            own.insert(own.end(), mine->begin(), mine->end());
    // Two copies change first: the game's, which must stay valid, and what the others are known to have, which keeps this
    // machine's own changes not yet told
    std::vector<Copies> copies(regions_.size());
    for (const Run &run : *runs) {
        Copies &copy = copies[run.region];
        if (copy.now.empty()) {
            copy.now.assign(regions_[run.region].bytes.begin(), regions_[run.region].bytes.end());
            copy.told = told_[run.region];
        }
        if (adds_up(regions_[run.region].kind)) {
            put_sum(run, own, copy);
            continue;
        }
        for (std::size_t i = 0; i < run.bytes.size(); ++i)
            if (!told_since(own, run, run.offset + i))
                copy.now[run.offset + i] = copy.told[run.offset + i] = run.bytes[i];
    }
    for (std::size_t i = 0; i < regions_.size(); ++i)
        if (!copies[i].now.empty() && !region_valid(regions_[i].kind, copies[i].now))
            return false;
    for (std::size_t i = 0; i < regions_.size(); ++i)
        if (!copies[i].now.empty()) {
            std::ranges::copy(copies[i].now, regions_[i].bytes.begin());
            told_[i] = std::move(copies[i].told);
        }
    return true;
}

std::vector<std::uint8_t> SharedWorld::passed_on(std::span<const std::uint8_t> bytes) const {
    ByteWriter out;
    if (const auto runs = read_runs(bytes))
        for (const Run &run : *runs)
            if (!run.added)
                put_run(out, run.region, false, run.offset, run.bytes);
    return out.take();
}

} // namespace port::coop
