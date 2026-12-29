// (coop_world.hpp) A run: the region (its top bit: to add, for counts and the purse, which goes whole), the offset and length (16 bits each), the bytes.
#include "coop_world.hpp"

#include "coop_bytes.hpp"

#include <algorithm>
#include <stdexcept>

namespace port::coop {
namespace {

constexpr std::uint8_t added_bit = 0x80;
constexpr std::size_t run_head = 5;
constexpr std::size_t same_bytes_joined = 4; // a gap this short costs less inside a run than a new run's head
constexpr std::size_t dropped_bytes = 0x14, trigger_bytes = 4;

std::int32_t word(std::span<const std::uint8_t> bytes) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(bytes[i]) << (8 * i);
    return static_cast<std::int32_t>(value);
}

void put_word(std::span<std::uint8_t> bytes, std::int64_t value) {
    for (std::size_t i = 0; i < 4; ++i)
        bytes[i] = static_cast<std::uint8_t>(value >> (8 * i));
}

bool adds_up(RegionKind kind) {
    return kind == RegionKind::counts || kind == RegionKind::purse;
}

// `change` added to what is there, within the kind's bounds; both of the run's length
void add(RegionKind kind, std::span<std::uint8_t> to, std::span<const std::uint8_t> change) {
    if (kind == RegionKind::purse) {
        put_word(to, std::clamp<std::int64_t>(std::int64_t{word(to)} + word(change), 0, purse_most));
        return;
    }
    for (std::size_t i = 0; i < to.size(); ++i)
        to[i] = static_cast<std::uint8_t>(std::clamp(to[i] + static_cast<std::int8_t>(change[i]), 0, count_most));
}

std::uint16_t half(std::span<const std::uint8_t> bytes, std::size_t at) {
    return static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8);
}

bool dropped_valid(std::span<const std::uint8_t> record) {
    return record[0x0E] <= 1 && half(record, 0x0C) < items_all;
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
    case RegionKind::purse: return bytes.size() == 4 && word(bytes) >= 0 && word(bytes) <= purse_most;
    case RegionKind::dropped_items: return each_valid(bytes, dropped_bytes, dropped_valid);
    case RegionKind::trigger_items: return each_valid(bytes, trigger_bytes, trigger_valid);
    }
    return false;
}

SharedWorld::SharedWorld(std::vector<Region> regions) : regions_(std::move(regions)) {
    if (regions_.size() > regions_most)
        throw std::invalid_argument("too many regions");
    for (const Region &region : regions_) {
        if (region.bytes.size() > region_bytes_most)
            throw std::invalid_argument("a region too large");
        if (region.kind == RegionKind::purse && region.bytes.size() != 4)
            throw std::invalid_argument("a purse is four bytes");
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
        const bool adds = adds_up(regions_[region].kind);
        if (regions_[region].kind == RegionKind::purse) {
            if (written + run_head + 4 <= most && word(now) != word(told)) {
                std::vector<std::uint8_t> change(4);
                put_word(change, std::int64_t{word(now)} - word(told));
                put_run(out, region, true, 0, change);
                std::ranges::copy(now, told.begin());
                written += run_head + 4;
            }
            continue;
        }
        for (std::size_t from = 0; written + run_head < most;) {
            const Stretch change = next_change(now, told, from);
            if (change.end == from)
                break;
            const std::size_t length = std::min(change.end - change.first, most - written - run_head);
            std::vector<std::uint8_t> bytes(now.begin() + change.first, now.begin() + change.first + length);
            if (adds)
                for (std::size_t i = 0; i < length; ++i)
                    bytes[i] = static_cast<std::uint8_t>(bytes[i] - told[change.first + i]);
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
    const std::size_t piece = (most - run_head) / (dropped_bytes * trigger_bytes) * (dropped_bytes * trigger_bytes);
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
            (regions_[run.region].kind == RegionKind::purse && run.bytes.size() != 4) ||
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

bool SharedWorld::accept(std::span<const std::uint8_t> bytes, const std::deque<std::vector<std::uint8_t>> &untaken) {
    const auto runs = read_runs(bytes);
    if (!runs)
        return false;
    std::vector<Run> own;
    for (const auto &each : untaken)
        if (const auto mine = read_runs(each))
            own.insert(own.end(), mine->begin(), mine->end());
    // Two copies change first: the game's, which must stay valid, and what the others are known to have, which keeps this
    // machine's own changes not yet told
    std::vector<std::vector<std::uint8_t>> now(regions_.size()), told(regions_.size());
    for (const Run &run : *runs) {
        if (now[run.region].empty()) {
            now[run.region].assign(regions_[run.region].bytes.begin(), regions_[run.region].bytes.end());
            told[run.region] = told_[run.region];
        }
        for (auto *copy : {&now[run.region], &told[run.region]}) {
            const auto there = std::span(*copy).subspan(run.offset, run.bytes.size());
            if (run.added)
                add(regions_[run.region].kind, there, run.bytes);
            else
                for (std::size_t i = 0; i < run.bytes.size(); ++i)
                    if (!told_since(own, run, run.offset + i))
                        there[i] = run.bytes[i];
        }
    }
    for (std::size_t i = 0; i < regions_.size(); ++i)
        if (!now[i].empty() && !region_valid(regions_[i].kind, now[i]))
            return false;
    for (std::size_t i = 0; i < regions_.size(); ++i)
        if (!now[i].empty()) {
            std::ranges::copy(now[i], regions_[i].bytes.begin());
            told_[i] = std::move(told[i]);
        }
    return true;
}

} // namespace port::coop
