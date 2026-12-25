#include "mod_section.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <string_view>

#include "deps/miniz-3.1.2/miniz.h"

namespace port::saves {
namespace {

constexpr std::array<std::uint8_t, 8> kMagic = {'H', 'L', 'M', 'O', 'D', 'S', 0, 0};
constexpr std::size_t kHeader = 20;

std::uint32_t get32(const std::uint8_t *p) {
    return (std::uint32_t)p[0] | (std::uint32_t)p[1] << 8 | (std::uint32_t)p[2] << 16 | (std::uint32_t)p[3] << 24;
}

void put32(std::uint8_t *p, std::size_t v) {
    for (int i = 0; i < 4; i++)
        p[i] = (std::uint8_t)(v >> (8 * i));
}

// PortModMapState's tables, by the names the JSON has them by
struct Table {
    const char *name;
    std::size_t offset, size;
};
#define TABLE(field) {#field, offsetof(PortModMapState, field), sizeof(PortModMapState::field)}
constexpr Table kTables[] = {
    TABLE(script_flags),  TABLE(object_flags),  TABLE(death_counts),
    TABLE(pickup_counts), TABLE(dropped_items), TABLE(object_marks),
};
#undef TABLE

std::string to_hex(std::span<const std::uint8_t> bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string text;
    text.reserve(bytes.size() * 2);
    for (std::uint8_t byte : bytes) {
        text += digits[byte >> 4];
        text += digits[byte & 15];
    }
    return text;
}

int hex_digit(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// all of `out`, or (text of another length, or not hex) nothing
void from_hex(const cJSON *item, std::span<std::uint8_t> out) {
    const char *text = cJSON_GetStringValue(item);
    if (text == nullptr || std::strlen(text) != out.size() * 2)
        return;
    std::vector<std::uint8_t> bytes(out.size());
    for (std::size_t i = 0; i < bytes.size(); i++) {
        int high = hex_digit(text[i * 2]), low = hex_digit(text[i * 2 + 1]);
        if (high < 0 || low < 0)
            return;
        bytes[i] = (std::uint8_t)(high << 4 | low);
    }
    std::copy(bytes.begin(), bytes.end(), out.begin());
}

std::string text_of(const cJSON *object, const char *name) {
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, name));
    return text != nullptr ? text : "";
}

void replace(cJSON *object, const char *name, cJSON *item) {
    cJSON_DeleteItemFromObjectCaseSensitive(object, name);
    cJSON_AddItemToObject(object, name, item);
}

// an entry of a table, and the table when it was its last
void forget(cJSON *object, const char *table, const char *name) {
    cJSON *entries = cJSON_GetObjectItemCaseSensitive(object, table);
    cJSON_DeleteItemFromObjectCaseSensitive(entries, name);
    if (entries != nullptr && entries->child == nullptr)
        cJSON_DeleteItemFromObjectCaseSensitive(object, table);
}

std::uint8_t byte_of(const cJSON *number) { // 0: not one
    return cJSON_IsNumber(number) && number->valuedouble >= 0 && number->valuedouble <= 255 ? (std::uint8_t)number->valueint : 0;
}

std::string name_or_number(const cJSON *item) {
    if (cJSON_IsNumber(item))
        return std::to_string(item->valueint);
    return cJSON_IsString(item) ? item->valuestring : "";
}

bool any_set(std::span<const std::uint8_t> bytes) {
    return std::any_of(bytes.begin(), bytes.end(), [](std::uint8_t byte) { return byte != 0; });
}

constexpr const char *kHeld[PORT_MOD_HELD_COUNT] = {"weapon", "shield", "helm", "armor", "gauntlet",
                                                    "boot", "ring", "bracelet", "amulet", "shortcut", "spell"};

bool get_vector(const cJSON *object, const char *name, float out[3]) {
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(object, name);
    if (!cJSON_IsArray(list) || cJSON_GetArraySize(list) != 3)
        return false;
    for (int i = 0; i < 3; i++) {
        const cJSON *value = cJSON_GetArrayItem(list, i);
        if (!cJSON_IsNumber(value) || !(value->valuedouble > -1e7 && value->valuedouble < 1e7))
            return false;
        out[i] = (float)value->valuedouble;
    }
    return true;
}

} // namespace

ModSection::ModSection() : root_(cJSON_CreateObject()) {}

std::optional<ModSection> ModSection::read(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < kHeader || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin()) ||
        get32(&bytes[8]) != kVersion)
        return std::nullopt;
    std::size_t unpacked = get32(&bytes[12]), packed = get32(&bytes[16]);
    if (packed != bytes.size() - kHeader || unpacked == 0 || unpacked > kMostUnpacked)
        return std::nullopt;
    std::string text(unpacked, '\0');
    mz_ulong got = (mz_ulong)unpacked;
    if (mz_uncompress((unsigned char *)text.data(), &got, &bytes[kHeader], (mz_ulong)packed) != MZ_OK || got != unpacked)
        return std::nullopt;
    cJSON *root = cJSON_ParseWithLength(text.data(), text.size());
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return std::nullopt;
    }
    return ModSection(root);
}

std::vector<std::uint8_t> ModSection::bytes() const {
    char *text = cJSON_PrintUnformatted(root_.get());
    if (text == nullptr)
        return {};
    std::size_t size = std::strlen(text);
    mz_ulong packed = mz_compressBound((mz_ulong)size);
    std::vector<std::uint8_t> out(kHeader + packed);
    bool ok = size <= kMostUnpacked &&
              mz_compress2(&out[kHeader], &packed, (const unsigned char *)text, (mz_ulong)size, MZ_BEST_COMPRESSION) == MZ_OK;
    cJSON_free(text);
    if (!ok)
        return {};
    std::copy(kMagic.begin(), kMagic.end(), out.begin());
    put32(&out[8], kVersion);
    put32(&out[12], size);
    put32(&out[16], packed);
    out.resize(kHeader + packed);
    return out;
}

ModSection ModSection::copy() const {
    return ModSection(cJSON_Duplicate(root_.get(), 1));
}

bool ModSection::empty() const {
    return root_->child == nullptr;
}

cJSON *ModSection::object(const char *name) {
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root_.get(), name);
    if (!cJSON_IsObject(item)) {
        item = cJSON_CreateObject();
        replace(root_.get(), name, item);
    }
    return item;
}

std::vector<ModName> ModSection::mods() const {
    std::vector<ModName> out;
    const cJSON *mod;
    cJSON_ArrayForEach(mod, cJSON_GetObjectItemCaseSensitive(root_.get(), "mods")) {
        if (mod->string != nullptr)
            out.push_back({mod->string, text_of(mod, "name"), text_of(mod, "version")});
    }
    return out;
}

void ModSection::set_mod(const ModName &mod) {
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "name", mod.name.c_str());
    cJSON_AddStringToObject(entry, "version", mod.version.c_str());
    replace(object("mods"), mod.id.c_str(), entry);
}

std::optional<PortModMapState> ModSection::map(const std::string &name) const {
    const cJSON *maps = cJSON_GetObjectItemCaseSensitive(root_.get(), "maps");
    const cJSON *entry = cJSON_GetObjectItemCaseSensitive(maps, name.c_str());
    if (!cJSON_IsObject(entry))
        return std::nullopt;
    PortModMapState state{};
    auto *bytes = reinterpret_cast<std::uint8_t *>(&state);
    state.visited = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(entry, "visited"));
    for (const Table &table : kTables)
        from_hex(cJSON_GetObjectItemCaseSensitive(entry, table.name), {bytes + table.offset, table.size});
    return state;
}

void ModSection::set_map(const std::string &name, int number, const PortModMapState &state) {
    const auto *bytes = reinterpret_cast<const std::uint8_t *>(&state);
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddNumberToObject(entry, "number", number);
    if (state.visited)
        cJSON_AddTrueToObject(entry, "visited");
    for (const Table &table : kTables) {
        std::span<const std::uint8_t> row(bytes + table.offset, table.size);
        if (any_set(row))
            cJSON_AddStringToObject(entry, table.name, to_hex(row).c_str());
    }
    replace(object("maps"), name.c_str(), entry);
}

std::vector<std::string> ModSection::numbers() const {
    std::vector<std::string> out;
    const cJSON *map;
    cJSON_ArrayForEach(map, cJSON_GetObjectItemCaseSensitive(root_.get(), "maps")) {
        const cJSON *number = cJSON_GetObjectItemCaseSensitive(map, "number");
        if (map->string != nullptr && cJSON_IsNumber(number))
            out.push_back(std::string(map->string) + "=" + std::to_string(number->valueint));
    }
    std::sort(out.begin(), out.end());
    return out;
}

void ModSection::forget_numbers() {
    cJSON *map;
    cJSON_ArrayForEach(map, cJSON_GetObjectItemCaseSensitive(root_.get(), "maps"))
        cJSON_DeleteItemFromObjectCaseSensitive(map, "number");
}

std::string ModSection::item_numbers() const {
    return text_of(root_.get(), "item_numbers");
}

void ModSection::set_item_numbers(const std::string &hash) {
    cJSON_DeleteItemFromObjectCaseSensitive(root_.get(), "item_numbers");
    if (!hash.empty())
        cJSON_AddStringToObject(root_.get(), "item_numbers", hash.c_str());
}

std::optional<PortModItemState> ModSection::item(const std::string &name) const {
    const cJSON *entry =
        cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root_.get(), "items"), name.c_str());
    if (!cJSON_IsObject(entry))
        return std::nullopt;
    PortModItemState state{};
    const cJSON *shops = cJSON_GetObjectItemCaseSensitive(entry, "shops");
    state.count = byte_of(cJSON_GetObjectItemCaseSensitive(entry, "count"));
    for (int shop = 0; shop < PORT_MOD_SAVE_SHOPS; shop++)
        state.shop_stock[shop] = byte_of(cJSON_GetArrayItem(shops, shop));
    state.closed = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(entry, "closed"));
    from_hex(cJSON_GetObjectItemCaseSensitive(entry, "level"), state.level);
    return state;
}

void ModSection::set_item(const std::string &name, const PortModItemState *state) {
    if (state == nullptr) {
        forget(root_.get(), "items", name.c_str());
        return;
    }
    cJSON *entry = cJSON_CreateObject();
    if (state->count != 0)
        cJSON_AddNumberToObject(entry, "count", state->count);
    if (any_set(state->shop_stock)) {
        cJSON *shops = cJSON_AddArrayToObject(entry, "shops");
        for (std::uint8_t stock : state->shop_stock)
            cJSON_AddItemToArray(shops, cJSON_CreateNumber(stock));
    }
    if (state->closed)
        cJSON_AddTrueToObject(entry, "closed");
    if (any_set(state->level))
        cJSON_AddStringToObject(entry, "level", to_hex(state->level).c_str());
    replace(object("items"), name.c_str(), entry);
}

std::string ModSection::held(PortModHeld where) const {
    return text_of(cJSON_GetObjectItemCaseSensitive(root_.get(), "held"), kHeld[where]);
}

void ModSection::set_held(PortModHeld where, const std::string &item) {
    replace(object("held"), kHeld[where], cJSON_CreateString(item.c_str()));
}

void ModSection::forget_held() {
    cJSON_DeleteItemFromObjectCaseSensitive(root_.get(), "held");
}

bool ModSection::knows_magic(const std::string &name) const {
    return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root_.get(), "magic"), name.c_str()));
}

void ModSection::learn_magic(const std::string &name) {
    replace(object("magic"), name.c_str(), cJSON_CreateTrue());
}

void ModSection::forget_magic(const std::string &name) {
    forget(root_.get(), "magic", name.c_str());
}

std::vector<LyingItem> ModSection::lying() const {
    std::vector<LyingItem> out;
    const cJSON *entry;
    cJSON_ArrayForEach(entry, cJSON_GetObjectItemCaseSensitive(root_.get(), "lying")) {
        const cJSON *trigger = cJSON_GetObjectItemCaseSensitive(entry, "trigger");
        LyingItem one{name_or_number(cJSON_GetObjectItemCaseSensitive(entry, "map")), text_of(entry, "item"),
                      cJSON_IsNumber(trigger) ? byte_of(trigger) : -1, {}};
        from_hex(cJSON_GetObjectItemCaseSensitive(entry, "record"), one.record);
        if (!one.map.empty() && !one.item.empty())
            out.push_back(one);
    }
    return out;
}

void ModSection::set_lying(const std::vector<LyingItem> &lying) {
    cJSON_DeleteItemFromObjectCaseSensitive(root_.get(), "lying");
    cJSON *list = lying.empty() ? nullptr : cJSON_AddArrayToObject(root_.get(), "lying");
    for (const LyingItem &one : lying) {
        cJSON *entry = cJSON_CreateObject();
        cJSON_AddStringToObject(entry, "map", one.map.c_str());
        cJSON_AddStringToObject(entry, "item", one.item.c_str());
        if (one.trigger >= 0)
            cJSON_AddNumberToObject(entry, "trigger", one.trigger);
        else
            cJSON_AddStringToObject(entry, "record", to_hex(one.record).c_str());
        cJSON_AddItemToArray(list, entry);
    }
}

std::string ModSection::scripts() const {
    const cJSON *all = cJSON_GetObjectItemCaseSensitive(root_.get(), "scripts");
    if (!cJSON_IsObject(all) || all->child == nullptr)
        return {};
    std::unique_ptr<char, decltype(&cJSON_free)> text(cJSON_PrintUnformatted(all), &cJSON_free);
    return text != nullptr ? std::string(text.get()) : std::string();
}

void ModSection::set_scripts(const std::string &json) {
    cJSON_DeleteItemFromObjectCaseSensitive(root_.get(), "scripts");
    cJSON *all = json.empty() ? nullptr : cJSON_ParseWithLength(json.data(), json.size());
    if (all != nullptr && cJSON_IsObject(all) && all->child != nullptr) {
        cJSON_AddItemToObject(root_.get(), "scripts", all);
    } else {
        cJSON_Delete(all);
    }
}

bool ModSection::has_things_of(const std::string &mod) const {
    if (cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root_.get(), "scripts"), mod.c_str()) != nullptr)
        return true;
    const std::string start = mod + "/";
    for (const char *table : {"maps", "items", "magic"}) {
        const cJSON *entry;
        cJSON_ArrayForEach(entry, cJSON_GetObjectItemCaseSensitive(root_.get(), table)) {
            if (entry->string != nullptr && std::string_view(entry->string).starts_with(start))
                return true;
        }
    }
    const auto all = lying();
    return std::any_of(all.begin(), all.end(), [&](const LyingItem &one) {
        return one.map.starts_with(start) || one.item.starts_with(start);
    });
}

void ModSection::forget_idle_mods() {
    for (const ModName &mod : mods()) {
        if (!has_things_of(mod.id))
            forget(root_.get(), "mods", mod.id.c_str());
    }
}

std::optional<ModPlace> ModSection::place() const {
    const cJSON *entry = cJSON_GetObjectItemCaseSensitive(root_.get(), "place");
    ModPlace place{text_of(entry, "map"), {}, {}};
    if (place.map.empty() || !get_vector(entry, "position", place.position) || !get_vector(entry, "rotation", place.rotation))
        return std::nullopt;
    return place;
}

void ModSection::set_place(const ModPlace *place) {
    cJSON_DeleteItemFromObjectCaseSensitive(root_.get(), "place");
    if (place == nullptr)
        return;
    cJSON *entry = object("place");
    cJSON_AddStringToObject(entry, "map", place->map.c_str());
    cJSON_AddItemToObject(entry, "position", cJSON_CreateFloatArray(place->position, 3));
    cJSON_AddItemToObject(entry, "rotation", cJSON_CreateFloatArray(place->rotation, 3));
}

} // namespace port::saves
