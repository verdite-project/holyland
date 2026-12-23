#include "content.hpp"

#include <algorithm>
#include <charconv>
#include <cstring>

namespace port::content {
namespace {

constexpr int kFormat = 1;
constexpr std::size_t kNameRoom = 0x2E;    // of a record of item_nam.prm: the name
constexpr std::size_t kFileNumberAt = 0x30; // the number in the names of its models' files
constexpr std::size_t kStateAt = 0x32;     // bits 2 and 3: 1, an item that is there
constexpr int kMostInShop = 99;

const cJSON *get(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

int disc_number(std::string_view text) {
    int number = -1;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    const bool whole = error == std::errc() && end == text.data() + text.size();
    return whole && number >= 0 && number < PORT_CONTENT_DISC_ITEMS ? number : -1;
}

// A whole number in a JSON object from `least` to `most`; -1: it has none. `ok` false: it has something else
int amount(const cJSON *object, const char *name, int most, bool &ok) {
    const cJSON *value = get(object, name);
    if (value == nullptr) {
        return -1;
    }
    if (!cJSON_IsNumber(value) || !(value->valuedouble >= 0 && value->valuedouble <= most)) {
        ok = false;
        return -1;
    }
    return value->valueint;
}

std::span<std::uint8_t> record_of(std::array<Bytes, 4> &tables, ParamTable table, int item) {
    const TableInfo &info = table_info(table);
    Bytes &bytes = tables[static_cast<std::size_t>(table)];
    const std::size_t at = static_cast<std::size_t>(item - info.first_item) * info.record_size;
    if (item < info.first_item || at + info.record_size > bytes.size()) {
        return {};
    }
    return std::span(bytes).subspan(at, info.record_size);
}

} // namespace

struct Content::NamesOf final : Names {
    NamesOf(const Content &all, const std::string &mod) : all(all), mod(mod) {}
    int number(std::string_view name) const override {
        const int found = all.number(name);
        return found >= 0 ? found : all.number(mod + "/" + std::string(name));
    }
    int magic(std::string_view name) const override {
        const int found = all.magic(name);
        return found >= 0 ? found : all.magic(mod + "/" + std::string(name));
    }
    const Content &all;
    const std::string &mod;
};

bool Content::add(const std::string &mod, std::string_view json, const Tools &tools) {
    std::unique_ptr<cJSON, Delete> root(cJSON_ParseWithLength(json.data(), json.size()));
    if (!cJSON_IsObject(root.get())) {
        tools.problem(mod + ": content.json is left out: it is not JSON");
        return false;
    }
    const cJSON *format = get(root.get(), "format");
    if (!cJSON_IsNumber(format) || format->valueint != kFormat) {
        tools.problem(mod + ": content.json is left out: it is made for another Holyland (its \"format\" is not 1)");
        return false;
    }
    mods_.push_back({mod, std::move(root)});
    creatures_.add(mod, mods_.back().root.get(), tools.problem);
    magics_.add(mod, mods_.back().root.get(), tools.problem);
    return true;
}

void Content::number_items(const Tools &tools) {
    for (std::size_t m = 0; m < mods_.size(); m++) {
        std::vector<const cJSON *> own;
        for (const cJSON *json = get(mods_[m].root.get(), "items") ? get(mods_[m].root.get(), "items")->child : nullptr;
             json != nullptr; json = json->next) {
            own.push_back(json);
        }
        std::sort(own.begin(), own.end(), [](const cJSON *a, const cJSON *b) { return std::strcmp(a->string, b->string) < 0; });
        for (const cJSON *json : own) {
            const std::string name = mods_[m].id + "/" + (json->string != nullptr ? json->string : "");
            const cJSON *like = get(json, "like");
            const char *wrong = !cJSON_IsObject(json) || !good_name(json->string) ? "its name is not small letters, digits and _"
                                : !cJSON_IsNumber(like) || like->valueint < 0 || like->valueint >= PORT_CONTENT_DISC_ITEMS
                                    ? "\"like\" is not one of the game's items, 0 to 379"
                                : numbers_.contains(name)                ? "there are two of that name"
                                : limit() >= PORT_CONTENT_ITEM_ROOM      ? "there are more items than the game has room for"
                                                                         : nullptr;
            if (wrong != nullptr) {
                tools.problem(name + " is left out: " + wrong);
                continue;
            }
            numbers_[name] = limit();
            items_.push_back({name, m, json, like->valueint});
        }
    }
}

// Most of the game's weapons have no first magic, nor frames of the swing to ask for it in: it may be asked for from the
// swing's beginning to its last frame that strikes, and is cast at the first that does (decomp: PlayerItemDef, player/player.h)
static void set_magic_frames(std::span<std::uint8_t> weapon, bool cast_frame_given) {
    constexpr std::size_t kCast = 0x44, kWindowStart = 0x4A, kWindowEnd = 0x4C, kFirstStrike = 0x78, kLastStrike = 0x7A;
    const auto is_set = [&](std::size_t at) { return weapon[at] != 0 || weapon[at + 1] != 0; };
    const auto copy = [&](std::size_t from, std::size_t to) { std::copy_n(weapon.begin() + from, 2, weapon.begin() + to); };
    if (is_set(kWindowEnd)) {
        return;
    }
    weapon[kWindowStart] = 1;
    copy(kLastStrike, kWindowEnd);
    if (!cast_frame_given) {
        copy(kFirstStrike, kCast);
    }
}

void Content::set_fields(const Mod &mod, const std::string &what, const cJSON *json, int item, int like,
                         std::array<Bytes, 4> &tables, const Tools &tools) const {
    static constexpr const char *kNotFields[] = {"like", "name", "text", "model", "behaviour"};
    const NamesOf names(*this, mod.id);
    for (const cJSON *value = json->child; value != nullptr; value = value->next) {
        const std::string_view name = value->string;
        if (std::any_of(std::begin(kNotFields), std::end(kNotFields), [&](const char *other) { return name == other; })) {
            continue;
        }
        const auto fields = item_fields();
        const auto field = std::find_if(fields.begin(), fields.end(), [&](const ParamField &f) { return name == f.name; });
        std::string wrong = "there is no such field";
        if (field != fields.end()) {
            wrong = field->table != ParamTable::name && field->table != table_of(like)
                        ? "that kind of item has no such field"
                        : set_field(*field, value, names, record_of(tables, field->table, item));
        }
        if (!wrong.empty()) {
            tools.problem(what + ": \"" + std::string(name) + "\" is left out: " + wrong);
        }
    }
    if (table_of(like) == ParamTable::weapon && get(json, "magic") != nullptr) {
        set_magic_frames(record_of(tables, ParamTable::weapon, item), get(json, "magic_frame") != nullptr);
    }
}

void Content::set_model(const Mod &mod, const std::string &what, const cJSON *json, int item, int like,
                        std::array<Bytes, 4> &tables, const Tools &tools) {
    const cJSON *path = get(json, "model");
    if (path == nullptr) {
        return;
    }
    if (!cJSON_IsString(path)) {
        tools.problem(what + ": its model is left out: \"model\" is not a file's name");
        return;
    }
    const auto record = record_of(tables, ParamTable::name, item);
    const ModelOfItem model = {mod.id, path->valuestring, like, record[kFileNumberAt] | record[kFileNumberAt + 1] << 8,
                               PORT_CONTENT_FIRST_MODEL + models_};
    const std::string wrong = tools.make_model(model);
    if (!wrong.empty()) {
        tools.problem(what + ": its model " + model.path + " is left out: " + wrong);
        return;
    }
    models_++;
    record[kFileNumberAt] = static_cast<std::uint8_t>(model.number);
    record[kFileNumberAt + 1] = static_cast<std::uint8_t>(model.number >> 8);
}

void Content::make_item(int number, std::array<Bytes, 4> &tables, const Tools &tools) {
    Item &item = items_[static_cast<std::size_t>(number - PORT_CONTENT_DISC_ITEMS)];
    for (const ParamTable table : {ParamTable::name, table_of(item.like)}) {
        const auto from = record_of(tables, table, item.like), to = record_of(tables, table, number);
        std::copy(from.begin(), from.end(), to.begin());
    }
    const auto record = record_of(tables, ParamTable::name, number);
    record[kStateAt] = static_cast<std::uint8_t>((record[kStateAt] & ~0x0C) | 0x04);
    const cJSON *name = get(item.json, "name"), *text = get(item.json, "text");
    tools.write_name(cJSON_IsString(name) ? name->valuestring : item.name.c_str() + item.name.find('/') + 1, record.data(), kNameRoom);
    if (cJSON_IsString(text)) {
        item.text = tools.add_message(text->valuestring);
        if (item.text == 0) {
            tools.problem(item.name + ": its text is left out: the game has no room for more");
        }
    }
    set_fields(mods_[item.mod], item.name, item.json, number, item.like, tables, tools);
    set_model(mods_[item.mod], item.name, item.json, number, item.like, tables, tools);
    set_behaviour(mods_[item.mod], item.name, item.json, number, tools);
}

// A path in the mod's folder of the files a script is, with no way out of it

void Content::set_behaviour(const Mod &mod, const std::string &what, const cJSON *json, int item, const Tools &tools) {
    const cJSON *path = get(json, "behaviour");
    if (path == nullptr) {
        return;
    }
    if (!cJSON_IsString(path) || !script_path(path->valuestring)) {
        tools.problem(what + ": its behaviour is left out: \"behaviour\" is not a script's path in the mod's folder");
        return;
    }
    behaviours_[item] = mod.id + "/" + path->valuestring; // (a later mod's change has the last word)
}

const char *Content::behaviour(int item) const {
    const auto it = behaviours_.find(item);
    return it != behaviours_.end() ? it->second.c_str() : nullptr;
}

void Content::change_items(const Mod &mod, std::array<Bytes, 4> &tables, const Tools &tools) {
    const cJSON *changes = get(mod.root.get(), "changes");
    for (const cJSON *json = changes != nullptr ? changes->child : nullptr; json != nullptr; json = json->next) {
        const std::string what = mod.id + ": the change to item " + (json->string != nullptr ? json->string : "");
        const int item = json->string != nullptr ? disc_number(json->string) : -1;
        if (item < 0 || !cJSON_IsObject(json)) {
            tools.problem(what + " is left out: it is not one of the game's, 0 to 379");
            continue;
        }
        for (const cJSON *field = json->child; field != nullptr; field = field->next) {
            const auto [before, fresh] = changed_by_.try_emplace({item, field->string}, mod.id);
            if (!fresh && before->second != mod.id && tools.overlap) {
                tools.overlap(before->second, mod.id, "item " + std::to_string(item) + "'s " + field->string);
            }
            before->second = mod.id;
        }
        const cJSON *name = get(json, "name"), *text = get(json, "text");
        if (cJSON_IsString(name)) {
            tools.write_name(name->valuestring, record_of(tables, ParamTable::name, item).data(), kNameRoom);
        }
        if (text != nullptr) {
            tools.problem(what + ": \"text\" belongs in text.json's messages, " + std::to_string(500 + item));
        }
        set_fields(mod, what, json, item, item, tables, tools);
        set_model(mod, what, json, item, item, tables, tools);
        set_behaviour(mod, what, json, item, tools);
    }
}

void Content::read_shops(const Mod &mod, const Tools &tools) {
    const NamesOf names(*this, mod.id);
    const cJSON *shops = get(mod.root.get(), "shops");
    for (const cJSON *shop = shops != nullptr ? shops->child : nullptr; shop != nullptr; shop = shop->next) {
        const int number = shop->string != nullptr ? disc_number(shop->string) : -1;
        if (number < 0 || number >= PORT_CONTENT_SHOPS) {
            tools.problem(mod.id + ": a shop is left out: it is not one of the game's, 0 to 4");
            continue;
        }
        for (const cJSON *json = shop->child; json != nullptr; json = json->next) {
            const cJSON *stock = get(json, "stock");
            const bool endless = cJSON_IsString(stock) && std::strcmp(stock->valuestring, "endless") == 0;
            bool ok = cJSON_IsObject(json) && json->string != nullptr;
            PortShopLine line{};
            line.shop = number;
            line.item = ok ? names.number(json->string) : -1;
            line.stock = endless ? PORT_CONTENT_ENDLESS : amount(json, "stock", kMostInShop, ok);
            line.price = amount(json, "price", 0xFFFF, ok);
            line.pays = amount(json, "pays", 0xFFFF, ok);
            if (!ok || line.item <= 0) {
                tools.problem(mod.id + ": shop " + std::to_string(number) + "'s \"" + (json->string ? json->string : "") +
                              "\" is left out: " + (ok ? "there is no such item" : "a number in it is too large, or not one"));
                continue;
            }
            shop_lines_.push_back(line);
        }
    }
}

void Content::build(std::array<Bytes, 4> &tables, const Tools &tools) {
    number_items(tools);
    for (const ParamTable table : {ParamTable::name, ParamTable::carried, ParamTable::weapon, ParamTable::worn}) {
        const TableInfo &info = table_info(table);
        const int records = items_.empty() ? info.disc_rows : limit() - info.first_item;
        Bytes &bytes = tables[static_cast<std::size_t>(table)];
        bytes.resize(std::max(bytes.size(), static_cast<std::size_t>(records) * info.record_size));
    }
    // (the changes first: an item like a changed one is like it as the game has it now)
    for (const Mod &mod : mods_) {
        change_items(mod, tables, tools);
    }
    for (int item = PORT_CONTENT_DISC_ITEMS; item < limit(); item++) {
        make_item(item, tables, tools);
    }
    for (const Mod &mod : mods_) {
        read_shops(mod, tools);
    }
}

int Content::like(int item) const {
    if (item < 0 || item >= limit()) {
        return -1;
    }
    return item < PORT_CONTENT_DISC_ITEMS ? item : items_[static_cast<std::size_t>(item - PORT_CONTENT_DISC_ITEMS)].like;
}

int Content::text(int item) const {
    return item >= PORT_CONTENT_DISC_ITEMS && item < limit() ? items_[static_cast<std::size_t>(item - PORT_CONTENT_DISC_ITEMS)].text : 0;
}

const char *Content::name(int item) const {
    return item >= PORT_CONTENT_DISC_ITEMS && item < limit()
               ? items_[static_cast<std::size_t>(item - PORT_CONTENT_DISC_ITEMS)].name.c_str()
               : nullptr;
}

int Content::magic(std::string_view name) const {
    return magics_.row(name);
}

int Content::number(std::string_view name) const {
    const auto found = numbers_.find(name);
    return found != numbers_.end() ? found->second : disc_number(name);
}

} // namespace port::content
