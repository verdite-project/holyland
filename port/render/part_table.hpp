// What is known of each model part of a frame, by its key: filled again every frame, so it keeps its memory (a
// std::unordered_map makes and frees a node a part a frame).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <utility>
#include <vector>

// Key: ==, copied. Hash: a size_t of a Key. A reference or pointer to a value is good until the next at() or clear().
template <class Key, class Value, class Hash> class PartTable {
public:
    // The key's value, nullptr when it has none
    const Value *find(const Key &key) const {
        if (entries_.empty()) {
            return nullptr;
        }
        const uint32_t entry = slots_[slot_of(key)];
        return entry == EMPTY ? nullptr : &entries_[entry].second;
    }

    // The key's value, made (Value{}) when it has none
    Value &at(const Key &key) {
        if ((entries_.size() + 1) * 2 > slots_.size()) {
            grow();
        }
        uint32_t &entry = slots_[slot_of(key)];
        if (entry == EMPTY) {
            entry = uint32_t(entries_.size());
            entries_.emplace_back(key, Value{});
        }
        return entries_[entry].second;
    }

    void clear() {
        std::fill(slots_.begin(), slots_.end(), EMPTY);
        entries_.clear();
    }

    void swap(PartTable &other) noexcept {
        slots_.swap(other.slots_);
        entries_.swap(other.entries_);
    }

    size_t size() const { return entries_.size(); }

private:
    static constexpr uint32_t EMPTY = 0xFFFFFFFFu;

    // The slot the key is in, or the empty one it would go in (at least half of them are empty)
    size_t slot_of(const Key &key) const {
        const size_t mask = slots_.size() - 1;
        size_t slot = Hash{}(key) & mask;
        while (slots_[slot] != EMPTY && !(entries_[slots_[slot]].first == key)) {
            slot = (slot + 1) & mask;
        }
        return slot;
    }

    void grow() {
        slots_.assign(std::max<size_t>(64, slots_.size() * 2), EMPTY);
        for (size_t i = 0; i < entries_.size(); i++) {
            slots_[slot_of(entries_[i].first)] = uint32_t(i);
        }
    }

    std::vector<uint32_t> slots_; // (a power of two of them; an entry's index, or EMPTY)
    std::vector<std::pair<Key, Value>> entries_;
};
