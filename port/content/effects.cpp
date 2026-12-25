#include "effects.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>

#include "names_of_mod.hpp"

namespace port::content {
namespace {

// (decomp: EffectDef, effect/effect.h)
constexpr std::size_t kRecord = 0x120;
constexpr std::size_t kSizes = 0x00, kColours = 0x80;
constexpr int kKeys = 4; // of a size and of a colour, over its life
constexpr double kMostSize = 5000;

using Record = std::span<std::uint8_t>;

struct Part {
    std::size_t at, size;
};
// What an effect looks like, apart from how it moves: its sizes, its colours, its pictures and its model
constexpr Part kLook[] = {{0x00, 0x40}, {0x80, 0x10}, {0x90, 0x04}, {0x98, 0x04}, {0x9C, 0x03}, {0xA2, 0x03}, {0xF4, 0x09}, {0xFE, 0x02}, {0x11C, 0x04}};

const cJSON *get(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

int game_number(std::string_view text) {
    int number = -1;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    return error == std::errc() && end == text.data() + text.size() && number >= 0 && number < Effects::kDisc ? number : -1;
}

int game_number(const cJSON *json) {
    return cJSON_IsNumber(json) && json->valuedouble == std::floor(json->valuedouble) ? game_number(std::to_string(json->valueint)) : -1;
}

std::optional<std::array<int, 3>> colour_of(const cJSON *json) {
    const std::string_view text = cJSON_IsString(json) ? json->valuestring : "";
    unsigned value = 0;
    if (text.size() != 7 || text.front() != '#') {
        return std::nullopt;
    }
    const auto [end, error] = std::from_chars(text.data() + 1, text.data() + text.size(), value, 16);
    if (error != std::errc() || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return std::array{static_cast<int>(value >> 16), static_cast<int>(value >> 8 & 0xFF), static_cast<int>(value & 0xFF)};
}

// Shades of one colour, each as light as the effect's own at that time
std::string set_tint(Record record, const cJSON *value) {
    const auto colour = colour_of(value);
    if (!colour) {
        return "it is a colour, \"#rrggbb\"";
    }
    for (int key = 0; key < kKeys; key++) {
        const auto own = record.subspan(kColours + static_cast<std::size_t>(key) * 4, 3);
        const int light = *std::max_element(own.begin(), own.end());
        for (std::size_t i = 0; i < 3; i++) {
            own[i] = static_cast<std::uint8_t>((*colour)[i] * light / 255);
        }
    }
    return "";
}

std::string set_size(Record record, const cJSON *value) {
    if (!cJSON_IsNumber(value) || !(value->valuedouble > 0 && value->valuedouble <= kMostSize)) {
        return "it is a percentage, over 0 and up to 5000";
    }
    for (std::size_t i = 0; i < std::size_t{kKeys} * 4; i++) {
        if (i % 4 == 3) { // (x, y, z and one that is none)
            continue;
        }
        float size = 0;
        const auto at = record.subspan(kSizes + i * 4, sizeof(size));
        std::memcpy(&size, at.data(), sizeof(size));
        size = static_cast<float>(size * value->valuedouble / 100);
        std::memcpy(at.data(), &size, sizeof(size));
    }
    return "";
}

std::string set_one(Record record, const cJSON *value, const Names &names) {
    const std::string_view name = value->string;
    if (name == "tint") {
        return set_tint(record, value);
    }
    if (name == "size") {
        return set_size(record, value);
    }
    const auto fields = effect_fields();
    const auto field = std::find_if(fields.begin(), fields.end(), [&](const ParamField &f) { return name == f.name; });
    return field == fields.end() ? "an effect has no such field" : set_field(*field, value, names, record);
}

// The numbers of other effects in a record: three it sets off at frames of its own and the one it ends in; and, by how it moves, up to two
// more (effect/effect_kinds_a.c, fx_kinds.c)
constexpr std::size_t kThen[] = {0x10C, 0x10E, 0x110}, kOnEnd = 0x118, kMoves = 0x100;
struct SetOff {
    int moves;
    std::size_t at[2]; // (0: no second one)
};
constexpr SetOff kSetOff[] = {
    {5, {0xEC}},        {11, {0xEC}},       {12, {0xEC, 0xEE}}, {14, {0xF0}},       {18, {0xF0, 0xF2}}, {22, {0xEC, 0xF0}},
    {25, {0xF2}},       {27, {0xF0, 0xF2}}, {29, {0xEC, 0xF2}}, {30, {0xEE}},       {33, {0xF0}},       {34, {0xF0}},
    {38, {0xEE}},       {39, {0xEE, 0xF0}}, {41, {0xEE}},       {43, {0xF0, 0xF2}}, {46, {0xEC, 0xF2}}, {59, {0xF0}},
    {70, {0xEC, 0xF2}}, {71, {0xF0}},       {75, {0xEC}},       {80, {0xEC}},       {87, {0xEC, 0xEE}}, {89, {0xEC}},
};

int get16(Record record, std::size_t at) {
    return record[at] | record[at + 1] << 8;
}

void put16(Record record, std::size_t at, int value) {
    record[at] = static_cast<std::uint8_t>(value);
    record[at + 1] = static_cast<std::uint8_t>(value >> 8);
}

std::vector<std::size_t> set_off_by(Record record) {
    std::vector<std::size_t> out(std::begin(kThen), std::end(kThen));
    out.push_back(kOnEnd);
    const int moves = get16(record, kMoves);
    const auto more = std::find_if(std::begin(kSetOff), std::end(kSetOff), [&](const SetOff &one) { return one.moves == moves; });
    if (more != std::end(kSetOff)) {
        std::copy_if(std::begin(more->at), std::end(more->at), std::back_inserter(out), [](std::size_t at) { return at != 0; });
    }
    return out;
}

std::string left_out(const std::string &what, std::string_view kind, std::string_view name, std::string_view why) {
    std::string line = what;
    return line.append(": ").append(kind).append("\"").append(name).append("\" is left out: ").append(why);
}

// The file as it is made longer, record by record
class Maker final {
public:
    Maker(Bytes &file, const Names &names, const Problem &problem) : file(file), disc(file), names(names), problem(problem) {}

    Record record(int number) { return Record(file).subspan(static_cast<std::size_t>(number) * kRecord, kRecord); }
    void change(int number, const std::string &what, const std::string &mod, const cJSON *json) {
        set_fields(what, mod, json, number);
        if (get(json, "parts") != nullptr) {
            problem(what + ": \"parts\" is left out: change those effects themselves");
        }
    }
    // The effect `number`, in its place already as a copy of its like: its fields, and copies of its own of all it sets off
    void make(int number, const std::string &what, const std::string &mod, const cJSON *json);

private:
    void set_fields(const std::string &what, const std::string &mod, const cJSON *json, int number);
    void set_parts(const std::string &what, const std::string &mod, const cJSON *parts, const std::map<int, int> &copies);
    std::map<int, int> copy_parts(int number, const std::string &what); // the game's number -> its copy's

    Bytes &file;
    const Bytes disc; // as the disc has it, for what "looks_like" names
    const Names &names;
    const Problem &problem;
};

void Maker::set_fields(const std::string &what, const std::string &mod, const cJSON *json, int number) {
    const NamesOfMod own(names, mod);
    if (const cJSON *other = get(json, "looks_like"); other != nullptr) { // (first: its tint and size are of that look)
        const int look = game_number(other);
        if (look < 0) {
            problem(what + ": \"looks_like\" is left out: it is not one of the game's effects, 0 to 1023");
        }
        for (const Part &part : kLook) {
            if (look >= 0) {
                std::memcpy(record(number).data() + part.at, disc.data() + static_cast<std::size_t>(look) * kRecord + part.at, part.size);
            }
        }
    }
    for (const cJSON *value = json->child; value != nullptr; value = value->next) {
        const std::string_view name = value->string;
        const bool elsewhere = name == "like" || name == "looks_like" || name == "parts";
        const std::string wrong = elsewhere ? "" : set_one(record(number), value, own);
        if (!wrong.empty()) {
            problem(left_out(what, "", name, wrong));
        }
    }
}

std::map<int, int> Maker::copy_parts(int number, const std::string &what) {
    std::map<int, int> copies;
    std::vector<int> open{number};
    while (!open.empty()) {
        const int from = open.back();
        open.pop_back();
        for (const std::size_t at : set_off_by(record(from))) {
            const int part = get16(record(from), at);
            if (part == 0 || part >= Effects::kDisc) { // (none, or one of a mod's: that has its own already)
                continue;
            }
            const auto [copy, is_new] = copies.try_emplace(part, static_cast<int>(file.size() / kRecord));
            if (is_new && copy->second == PORT_CONTENT_EFFECT_ROOM) {
                problem(what + ": some of what it sets off stays the game's: there is no room for more");
                copies.erase(copy);
                return copies;
            }
            if (is_new) {
                file.resize(file.size() + kRecord);
                const Record of_game = record(part);
                std::copy(of_game.begin(), of_game.end(), record(copy->second).begin());
                open.push_back(copy->second);
            }
            put16(record(from), at, copy->second);
        }
    }
    return copies;
}

void Maker::set_parts(const std::string &what, const std::string &mod, const cJSON *parts, const std::map<int, int> &copies) {
    for (const cJSON *json = parts != nullptr ? parts->child : nullptr; json != nullptr; json = json->next) {
        const std::string part = json->string != nullptr ? json->string : "";
        const auto copy = copies.find(game_number(part));
        if (copy == copies.end() || !cJSON_IsObject(json)) {
            problem(left_out(what, "part ", part, "it sets off no such effect"));
            continue;
        }
        std::string of_part = what;
        of_part.append(": part ").append(part);
        set_fields(of_part, mod, json, copy->second);
    }
}

void Maker::make(int number, const std::string &what, const std::string &mod, const cJSON *json) {
    set_fields(what, mod, json, number);
    const std::map<int, int> copies = copy_parts(number, what);
    for (const auto &[part, copy] : copies) {
        for (const char *name : {"tint", "size"}) { // (what is wrong with them is told of the effect itself)
            if (const cJSON *value = get(json, name); value != nullptr) {
                set_one(record(copy), value, names);
            }
        }
    }
    set_parts(what, mod, get(json, "parts"), copies); // (last: a part's own are over the whole's)
}

} // namespace

void Effects::add(const std::string &mod, const cJSON *root, const Problem &problem) {
    std::vector<const cJSON *> own;
    for (const cJSON *json = get(root, "effects") ? get(root, "effects")->child : nullptr; json != nullptr; json = json->next) {
        own.push_back(json);
    }
    const auto text_of = [](const cJSON *json) { return json->string != nullptr ? json->string : ""; };
    std::sort(own.begin(), own.end(), [&](const cJSON *a, const cJSON *b) { return std::strcmp(text_of(a), text_of(b)) < 0; });
    for (const cJSON *json : own) {
        const std::string name = mod + "/" + text_of(json);
        const int like = game_number(get(json, "like"));
        const char *wrong = !cJSON_IsObject(json) || !good_name(text_of(json)) ? "its name is not small letters, digits and _"
                            : like < 0                      ? "\"like\" is not one of the game's effects, 0 to 1023"
                            : numbers_.contains(name)       ? "there are two of that name"
                            : std::ssize(effects_) == kMost ? "there are more effects than the game has room for (3072)"
                                                            : nullptr;
        if (wrong != nullptr) {
            problem("effect " + name + " is left out: " + wrong);
            continue;
        }
        numbers_[name] = kDisc + static_cast<int>(effects_.size());
        effects_.push_back({name, mod, json, like});
    }
    for (const cJSON *json = get(root, "effect_changes") ? get(root, "effect_changes")->child : nullptr; json != nullptr; json = json->next) {
        const int number = game_number(text_of(json));
        if (number < 0 || !cJSON_IsObject(json)) {
            problem(mod + ": effect_changes \"" + text_of(json) + "\" is left out: it is not one of the game's effects, 0 to 1023");
            continue;
        }
        changes_.push_back({mod, number, json});
    }
}

bool Effects::build(Bytes &sfx_prm, const Names &names, const Problem &problem) {
    if (empty()) {
        return true;
    }
    if (sfx_prm.size() != kDisc * kRecord) {
        problem("the mods' effects are left out: param/sfx.prm is not the one they are made for");
        return false;
    }
    Maker maker(sfx_prm, names, problem);
    for (const Change &change : changes_) { // (first: one like a changed one is like it as the game has it now)
        maker.change(change.number, change.mod + ": effect " + std::to_string(change.number), change.mod, change.json);
    }
    sfx_prm.resize((kDisc + effects_.size()) * kRecord); // (the named ones first: their numbers are known already)
    for (std::size_t i = 0; i < effects_.size(); i++) {
        const Record like = maker.record(effects_[i].like);
        std::copy(like.begin(), like.end(), maker.record(kDisc + static_cast<int>(i)).begin());
    }
    for (std::size_t i = 0; i < effects_.size(); i++) {
        maker.make(kDisc + static_cast<int>(i), "effect " + effects_[i].name, effects_[i].mod, effects_[i].json);
    }
    limit_ = static_cast<int>(sfx_prm.size() / kRecord);
    return true;
}

int Effects::number(std::string_view name) const {
    const auto found = numbers_.find(name);
    return found != numbers_.end() ? found->second : game_number(name);
}

} // namespace port::content
