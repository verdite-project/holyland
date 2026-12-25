#include "magics.hpp"

#include <algorithm>
#include <charconv>
#include <cstring>

#include "names_of_mod.hpp"

namespace port::content {
namespace {

constexpr std::size_t kRecord = 0x110;
constexpr std::size_t kNameRoom = 0x30; // (the menus' and notices' text of a row: its first bytes)
// Rows whose effect is none on the disc, and that no weapon (item_wpn.prm), no creature's attack (chr.prm) and no code
// of the game's names: found from the North American disc's tables and the decompilation (2026-12-20)
constexpr int kFreeRows[] = {210, 211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 223, 224, 225, 226,
                             227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239, 240, 241};

const cJSON *get(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

int game_row(std::string_view text) {
    int number = -1;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    return error == std::errc() && end == text.data() + text.size() && number >= 0 && number < Magics::kRows ? number : -1;
}

void set_fields(const std::string &what, const std::string &mod, const cJSON *json, const Names &names,
                std::uint8_t *record, const Problem &problem) {
    const NamesOfMod own(names, mod);
    for (const cJSON *value = json->child; value != nullptr; value = value->next) {
        const std::string_view name = value->string;
        if (name == "like" || name == "name" || name == "text" || name == "behaviour") {
            continue;
        }
        const auto fields = magic_fields();
        const auto field = std::find_if(fields.begin(), fields.end(), [&](const ParamField &f) { return name == f.name; });
        const std::string wrong = field == fields.end() ? "magic has no such field"
                                                        : set_field(*field, value, own, std::span(record, kRecord));
        if (!wrong.empty()) {
            problem(what + ": \"" + std::string(name) + "\" is left out: " + wrong);
        }
    }
}

// The script a JSON object names; "" none. `ok` false: it names one wrongly
std::string script_of(const std::string &mod, const cJSON *json, bool &ok) {
    const cJSON *behaviour = get(json, "behaviour");
    ok = behaviour == nullptr || (cJSON_IsString(behaviour) && script_path(behaviour->valuestring));
    return ok && behaviour != nullptr ? mod + "/" + behaviour->valuestring : "";
}

} // namespace

std::span<const int> Magics::free_rows() {
    return kFreeRows;
}

int Magics::most() {
    return static_cast<int>(std::size(kFreeRows)) + PORT_CONTENT_MAGIC_ROOM - kRows;
}

int Magics::row_of(std::size_t index) {
    return index < std::size(kFreeRows) ? kFreeRows[index] : kRows + static_cast<int>(index - std::size(kFreeRows));
}

int Magics::limit() const {
    return magics_.size() <= std::size(kFreeRows) ? kRows : row_of(magics_.size() - 1) + 1;
}

const Magics::Magic *Magics::magic(int row) const {
    const auto found = std::find(std::begin(kFreeRows), std::end(kFreeRows), row);
    if (row < kRows && found == std::end(kFreeRows)) {
        return nullptr;
    }
    const auto index = static_cast<std::size_t>(row < kRows ? found - std::begin(kFreeRows) : row - kRows + std::ssize(kFreeRows));
    return index < magics_.size() ? &magics_[index] : nullptr;
}

void Magics::add(const std::string &mod, const cJSON *root, const Problem &problem) {
    std::vector<const cJSON *> own;
    for (const cJSON *json = get(root, "magic") ? get(root, "magic")->child : nullptr; json != nullptr; json = json->next) {
        own.push_back(json);
    }
    std::sort(own.begin(), own.end(), [](const cJSON *a, const cJSON *b) { return std::strcmp(a->string, b->string) < 0; });
    for (const cJSON *json : own) {
        const std::string name = mod + "/" + json->string;
        const cJSON *like = get(json, "like");
        bool script_ok = true;
        std::string script = cJSON_IsObject(json) ? script_of(mod, json, script_ok) : "";
        const char *wrong = !cJSON_IsObject(json) || !good_name(json->string) ? "its name is not small letters, digits and _"
                            : !cJSON_IsNumber(like) || game_row(std::to_string(like->valueint)) < 0
                                ? "\"like\" is not one of the game's magic, 0 to 255"
                            : rows_.contains(name)                   ? "there are two of that name"
                            : !script_ok                             ? "\"behaviour\" is not a script's path in the mod's folder"
                            : std::ssize(magics_) == most()          ? "there is more magic than the game has room for (799)"
                                                                     : nullptr;
        if (wrong != nullptr) {
            problem(name + " is left out: " + wrong);
            continue;
        }
        rows_[name] = row_of(magics_.size());
        magics_.push_back({name, mod, std::move(script), json, like->valueint});
    }
    for (const cJSON *json = get(root, "magic_changes") ? get(root, "magic_changes")->child : nullptr; json != nullptr;
         json = json->next) {
        const int row = game_row(json->string);
        bool script_ok = true;
        const std::string script = cJSON_IsObject(json) ? script_of(mod, json, script_ok) : "";
        if (row < 0 || !cJSON_IsObject(json)) {
            problem(mod + ": magic_changes \"" + json->string + "\" is left out: it is not one of the game's magic, 0 to 255");
            continue;
        }
        changes_.push_back({mod, row, json});
        if (!script_ok) {
            problem(mod + ": magic " + json->string + "'s behaviour is left out: it is not a script's path in the mod's folder");
        } else if (!script.empty()) {
            behaviours_[row] = script; // (a later mod's has the last word)
        }
    }
}

bool Magics::build(Bytes &magic_prm, const Names &names, const WriteName &write_name, const AddMessage &add_message,
                   const Problem &problem) {
    if (empty()) {
        return true;
    }
    if (magic_prm.size() != kRows * kRecord) {
        problem("the mods' magic is left out: param/magic.prm is not the one it is made for");
        return false;
    }
    magic_prm.resize(static_cast<std::size_t>(limit()) * kRecord);
    const auto record = [&](int row) { return magic_prm.data() + static_cast<std::size_t>(row) * kRecord; };
    for (const Change &change : changes_) { // (first: magic like a changed one is like it as the game has it now)
        const cJSON *name = get(change.json, "name");
        if (cJSON_IsString(name)) {
            write_name(name->valuestring, record(change.row), kNameRoom);
        }
        if (get(change.json, "text") != nullptr) {
            problem(change.mod + ": magic " + std::to_string(change.row) + ": \"text\" belongs in text.json's messages, " + std::to_string(900 + change.row));
        }
        set_fields(change.mod + ": magic " + std::to_string(change.row), change.mod, change.json, names, record(change.row), problem);
    }
    for (std::size_t i = 0; i < magics_.size(); i++) {
        Magic &magic = magics_[i];
        const int row = row_of(i);
        std::memcpy(record(row), record(magic.like), kRecord);
        const cJSON *name = get(magic.json, "name");
        write_name(cJSON_IsString(name) ? name->valuestring : magic.name.c_str() + magic.mod.size() + 1, record(row), kNameRoom);
        set_fields(magic.name, magic.mod, magic.json, names, record(row), problem);
        const cJSON *text = get(magic.json, "text");
        magic.text = cJSON_IsString(text) ? add_message(text->valuestring) : 0;
        if (text != nullptr && magic.text == 0) {
            problem(magic.name + ": its text is left out: it is not a text, or the game has no room for more");
        }
    }
    return true;
}

int Magics::row(std::string_view name) const {
    const auto found = rows_.find(name);
    return found != rows_.end() ? found->second : game_row(name);
}

const char *Magics::name(int row) const {
    const Magic *found = magic(row);
    return found != nullptr ? found->name.c_str() : nullptr;
}

int Magics::like(int row) const {
    const Magic *found = magic(row);
    return found != nullptr ? found->like : -1;
}

int Magics::text(int row) const {
    const Magic *found = magic(row);
    return found != nullptr ? found->text : 0;
}

const char *Magics::behaviour(int row) const {
    if (const Magic *found = magic(row)) {
        return found->behaviour.empty() ? nullptr : found->behaviour.c_str();
    }
    const auto changed = behaviours_.find(row);
    return changed != behaviours_.end() ? changed->second.c_str() : nullptr;
}

} // namespace port::content
