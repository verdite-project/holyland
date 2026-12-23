#include "creatures.hpp"

#include <algorithm>
#include <charconv>
#include <cstring>

#include "port/content.h"

namespace port::content {
namespace {

constexpr std::size_t kRecord = 0x450;
constexpr std::size_t kDiscRecords = static_cast<std::size_t>(Creatures::kDiscKinds) * kRecord;
// (decomp: EntityParams.anim_effect_offsets and anim_sound_offsets) offsets from the file's start, by animation
constexpr std::size_t kOffsetLists[] = {0x130, 0x1B0};
constexpr std::size_t kOffsetsInList = 0x20;

const cJSON *get(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

int disc_kind(std::string_view text) {
    int number = -1;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    return error == std::errc() && end == text.data() + text.size() && number >= 0 && number < Creatures::kDiscKinds
               ? number
               : -1;
}

std::int32_t get32(const std::uint8_t *at) {
    std::uint32_t value = 0;
    std::memcpy(&value, at, sizeof(value));
    return static_cast<std::int32_t>(value);
}

void put32(std::uint8_t *at, std::int32_t value) {
    std::memcpy(at, &value, sizeof(value));
}

// What follows the disc's records, as far as the records say: false when one points outside the file
bool offsets_fit(const Bytes &file) {
    for (std::size_t record = 0; record < kDiscRecords; record += kRecord) {
        for (const std::size_t list : kOffsetLists) {
            for (std::size_t i = 0; i < kOffsetsInList; i++) {
                const std::int32_t offset = get32(file.data() + record + list + i * 4);
                if (offset != 0 && (offset < static_cast<std::int32_t>(kDiscRecords) ||
                                    static_cast<std::size_t>(offset) >= file.size())) {
                    return false;
                }
            }
        }
    }
    return true;
}

// The items a mod's file names: any by "<mod>/<name>" or number, its own by name alone too
struct ItemsOfMod final : Names {
    ItemsOfMod(const Names &all, const std::string &mod) : all(all), mod(mod) {}
    int number(std::string_view name) const override {
        const int found = all.number(name);
        return found >= 0 ? found : all.number(mod + "/" + std::string(name));
    }
    int magic(std::string_view name) const override {
        const int found = all.magic(name);
        return found >= 0 ? found : all.magic(mod + "/" + std::string(name));
    }
    const Names &all;
    const std::string &mod;
};

} // namespace

void Creatures::add(const std::string &mod, const cJSON *root, const Problem &problem) {
    std::vector<const cJSON *> own;
    for (const cJSON *json = get(root, "creatures") ? get(root, "creatures")->child : nullptr; json != nullptr;
         json = json->next) {
        own.push_back(json);
    }
    std::sort(own.begin(), own.end(), [](const cJSON *a, const cJSON *b) { return std::strcmp(a->string, b->string) < 0; });
    for (const cJSON *json : own) {
        const std::string name = mod + "/" + json->string;
        const cJSON *like = get(json, "like");
        const cJSON *behaviour = get(json, "behaviour");
        const char *wrong = !cJSON_IsObject(json) || !good_name(json->string) ? "its name is not small letters, digits and _"
                            : !cJSON_IsNumber(like) || like->valueint < 0 || like->valueint >= kDiscKinds
                                ? "\"like\" is not one of the game's creatures, 0 to 255"
                            : numbers_.contains(name) ? "there are two of that name"
                            : behaviour != nullptr && (!cJSON_IsString(behaviour) || !script_path(behaviour->valuestring))
                                ? "\"behaviour\" is not a script's path in the mod's folder"
                                : nullptr;
        if (wrong != nullptr) {
            problem(name + " is left out: " + wrong);
            continue;
        }
        numbers_[name] = limit();
        kinds_.push_back({name, mod, behaviour != nullptr ? mod + "/" + behaviour->valuestring : "", json, like->valueint});
    }
    for (const cJSON *json = get(root, "creature_changes") ? get(root, "creature_changes")->child : nullptr;
         json != nullptr; json = json->next) {
        const int kind = disc_kind(json->string);
        if (kind < 0 || !cJSON_IsObject(json)) {
            problem(mod + ": creature_changes \"" + json->string + "\" is left out: it is not one of the game's creatures, 0 to 255");
            continue;
        }
        changes_.push_back({mod, kind, json});
        const cJSON *behaviour = get(json, "behaviour");
        if (cJSON_IsString(behaviour) && script_path(behaviour->valuestring)) {
            behaviours_[kind] = mod + "/" + behaviour->valuestring; // (a later mod's has the last word)
        } else if (behaviour != nullptr) {
            problem(mod + ": creature " + json->string + "'s behaviour is left out: it is not a script's path in the mod's folder");
        }
    }
}

void Creatures::set_fields(const std::string &what, const std::string &mod, const cJSON *json, const Names &items,
                           std::uint8_t *record, const Problem &problem) const {
    const ItemsOfMod names(items, mod);
    for (const cJSON *value = json->child; value != nullptr; value = value->next) {
        const std::string_view name = value->string;
        if (name == "like" || name == "behaviour" || name == "name" || name == "model" || name == "actions" || name == "thinks") {
            continue;
        }
        const auto attacks = creature_attacks();
        if (const auto attack = std::find_if(attacks.begin(), attacks.end(), [&](const AttackRecords &a) { return name == a.name; });
            attack != attacks.end()) {
            set_attacks(what + ": " + attack->name, *attack, value, names, std::span(record, kRecord), problem);
            continue;
        }
        const auto fields = creature_fields();
        const auto field = std::find_if(fields.begin(), fields.end(), [&](const ParamField &f) { return name == f.name; });
        if (field == fields.end()) {
            problem(what + ": \"" + std::string(name) + "\" is left out: a creature has no such field");
            continue;
        }
        if (const std::string wrong = set_field(*field, value, names, std::span(record, kRecord)); !wrong.empty()) {
            problem(what + ": \"" + std::string(name) + "\" is left out: " + wrong);
        }
    }
}

namespace {

// The fields of one object of a list into `to`: every one of them one of `fields`
void set_object(const std::string &what, std::span<const ParamField> fields, const cJSON *object, const Names &names,
                std::span<std::uint8_t> to, const char *parts, const Problem &problem) {
    for (const cJSON *value = object->child; value != nullptr; value = value->next) {
        const std::string_view name = value->string;
        if (parts != nullptr && name == parts) {
            continue; // (set_attacks)
        }
        const auto field = std::find_if(fields.begin(), fields.end(), [&](const ParamField &f) { return name == f.name; });
        if (field == fields.end()) {
            problem(what + ": \"" + std::string(name) + "\" is left out: it has no such field");
        } else if (const std::string wrong = set_field(*field, value, names, to); !wrong.empty()) {
            problem(what + ": \"" + std::string(name) + "\" is left out: " + wrong);
        }
    }
}

// A list's objects, each into its own of `count` places of `size` from `first`; a null or a list too long is told
template <typename Each>
void for_each_listed(const std::string &what, const cJSON *list, int count, const Problem &problem, Each each) {
    if (!cJSON_IsArray(list)) {
        problem(what + " is left out: it is a list of objects");
        return;
    }
    if (cJSON_GetArraySize(list) > count) {
        problem(what + ": only the first " + std::to_string(count) + " are used");
    }
    int n = 0;
    for (const cJSON *object = list->child; object != nullptr && n < count; object = object->next, n++) {
        if (cJSON_IsNull(object)) {
            continue; // (the like's)
        }
        if (!cJSON_IsObject(object)) {
            problem(what + " " + std::to_string(n + 1) + " is left out: it is an object or null");
            continue;
        }
        each(n, object);
    }
}

} // namespace

void Creatures::set_attacks(const std::string &what, const AttackRecords &attacks, const cJSON *list, const Names &names,
                            std::span<std::uint8_t> record, const Problem &problem) {
    constexpr std::size_t kTakesMp = 0x1E, kMpDamage = 0x1F; // (a melee hit's: mp_damage counts only with bit 1 set)
    for_each_listed(what, list, attacks.count, problem, [&](int n, const cJSON *object) {
        const std::string one = what + " " + std::to_string(n + 1);
        const std::span<std::uint8_t> to = record.subspan(attacks.first + attacks.size * static_cast<std::size_t>(n), attacks.size);
        set_object(one, attacks.fields, object, names, to, attacks.parts, problem);
        const cJSON *parts = cJSON_GetObjectItemCaseSensitive(object, attacks.parts);
        if (parts == nullptr) {
            return;
        }
        for_each_listed(one + ": " + attacks.parts, parts, 3, problem, [&](int p, const cJSON *part) {
            const std::span<std::uint8_t> at = to.subspan(attacks.parts_first + attacks.part_size * static_cast<std::size_t>(p), attacks.part_size);
            set_object(one + ": " + attacks.parts + " " + std::to_string(p + 1), attacks.part_fields, part, names, at, nullptr, problem);
            if (std::string_view(attacks.name) == "melee" && cJSON_GetObjectItemCaseSensitive(part, "mp_damage") != nullptr) {
                at[kTakesMp] = static_cast<std::uint8_t>(at[kMpDamage] != 0 ? at[kTakesMp] | 2 : at[kTakesMp] & ~2);
            }
        });
    });
}

void Creatures::set_body(const Kind &kind, std::uint8_t *record, const MakeBody &make_body, const Problem &problem) {
    const cJSON *path = get(kind.json, "model"), *actions = get(kind.json, "actions");
    if (path == nullptr) {
        if (actions != nullptr) {
            problem(kind.name + ": \"actions\" is left out: they are the motions of its own \"model\"");
        }
        return;
    }
    if (!cJSON_IsString(path)) {
        problem(kind.name + ": its model is left out: \"model\" is not a file's name");
        return;
    }
    constexpr std::size_t kModelAt = 0x00, kFlagsAt = 0x10, kMotionsAt = 0x60, kActions = 0x20;
    constexpr std::uint16_t kTwoBlocks = 0x8000; // (decomp: CONTROLLER_FLAG_TWO_BLOCKS)
    const int flags = record[kFlagsAt] | record[kFlagsAt + 1] << 8;
    const BodyOfCreature body = {kind.mod, path->valuestring, record[kModelAt] | record[kModelAt + 1] << 8, kFirstBodyFile + bodies_,
                                 (flags & kTwoBlocks) != 0 ? std::size_t{0x100000} : std::size_t{0x80000}};
    std::vector<std::string> motions;
    if (const std::string wrong = make_body(body, &motions); !wrong.empty()) {
        problem(kind.name + ": its model " + body.path + " is left out: " + wrong);
        return;
    }
    bodies_++;
    record[kModelAt] = static_cast<std::uint8_t>(body.number);
    record[kModelAt + 1] = static_cast<std::uint8_t>(body.number >> 8);
    for (std::size_t slot = 0; slot < kActions; slot++) { // (the like's motions past the body's: its first)
        if (record[kMotionsAt + slot] >= motions.size()) {
            record[kMotionsAt + slot] = 0;
        }
    }
    // an action ("3", as the kind's code plays it) is the motion of that name
    for (const cJSON *action = actions != nullptr ? actions->child : nullptr; action != nullptr; action = action->next) {
        int slot = -1;
        const std::string_view key = action->string != nullptr ? action->string : "";
        const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), slot);
        const auto motion = cJSON_IsString(action) ? std::find(motions.begin(), motions.end(), action->valuestring) : motions.end();
        if (error != std::errc() || end != key.data() + key.size() || slot < 0 || static_cast<std::size_t>(slot) >= kActions) {
            problem(kind.name + ": action \"" + std::string(key) + "\" is left out: actions are 0 to 31");
        } else if (motion == motions.end()) {
            problem(kind.name + ": action " + std::string(key) + " is left out: its model has no animation of that name");
        } else {
            record[kMotionsAt + static_cast<std::size_t>(slot)] = static_cast<std::uint8_t>(motion - motions.begin());
        }
    }
}

void Creatures::set_mind(const std::string &what, const cJSON *json, std::uint8_t *record, const Problem &problem) {
    constexpr std::size_t kTypeAt = 0x02; // (decomp: EntityParams.entity_type)
    const cJSON *thinks = get(json, "thinks");
    if (thinks == nullptr) {
        return;
    }
    if (!cJSON_IsBool(thinks)) {
        problem(what + ": \"thinks\" is left out: it is true or false");
        return;
    }
    if (cJSON_IsTrue(thinks)) {
        record[kTypeAt] = PORT_CONTENT_SCRIPT_MIND;
    }
}

bool Creatures::build(Bytes &chr_prm, const Names &items, const MakeBody &make_body, const Problem &problem) {
    if (empty()) {
        return true;
    }
    if (chr_prm.size() < kDiscRecords || !offsets_fit(chr_prm)) {
        problem("the mods' creatures are left out: param/chr.prm is not the one they are made for");
        return false;
    }
    const std::size_t added = kinds_.size() * kRecord;
    if (chr_prm.size() + added > kRoom) {
        problem("the mods' creatures are left out: there are more than the game has room for (" +
                std::to_string((kRoom - chr_prm.size()) / kRecord) + ")");
        return false;
    }
    Bytes out(chr_prm.begin(), chr_prm.begin() + kDiscRecords);
    for (const Change &change : changes_) { // (first: a kind like a changed one is like it as the game has it now)
        set_fields(change.mod + ": creature " + std::to_string(change.kind), change.mod, change.json, items,
                   out.data() + static_cast<std::size_t>(change.kind) * kRecord, problem);
        set_mind(change.mod + ": creature " + std::to_string(change.kind), change.json,
                 out.data() + static_cast<std::size_t>(change.kind) * kRecord, problem);
    }
    for (const Kind &kind : kinds_) {
        const std::size_t at = out.size();
        out.insert(out.end(), out.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(kind.like) * kRecord),
                   out.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(kind.like + 1) * kRecord));
        set_fields(kind.name, kind.mod, kind.json, items, out.data() + at, problem);
        set_body(kind, out.data() + at, make_body, problem);
        set_mind(kind.name, kind.json, out.data() + at, problem);
    }
    out.insert(out.end(), chr_prm.begin() + kDiscRecords, chr_prm.end());
    // every record's offsets into what followed the disc's records, now that it is `added` further on
    for (std::size_t record = 0; record < static_cast<std::size_t>(limit()) * kRecord; record += kRecord) {
        for (const std::size_t list : kOffsetLists) {
            for (std::size_t i = 0; i < kOffsetsInList; i++) {
                std::uint8_t *at = out.data() + record + list + i * 4;
                if (const std::int32_t offset = get32(at); offset != 0) {
                    put32(at, offset + static_cast<std::int32_t>(added));
                }
            }
        }
    }
    chr_prm = std::move(out);
    return true;
}

int Creatures::number(std::string_view name) const {
    const auto found = numbers_.find(name);
    return found != numbers_.end() ? found->second : -1;
}

const char *Creatures::name(int kind) const {
    return kind >= kDiscKinds && kind < limit() ? kinds_[static_cast<std::size_t>(kind - kDiscKinds)].name.c_str() : nullptr;
}

const char *Creatures::behaviour(int kind) const {
    if (kind >= kDiscKinds && kind < limit()) {
        const std::string &path = kinds_[static_cast<std::size_t>(kind - kDiscKinds)].behaviour;
        return path.empty() ? nullptr : path.c_str();
    }
    const auto found = behaviours_.find(kind);
    return found != behaviours_.end() ? found->second.c_str() : nullptr;
}

} // namespace port::content
