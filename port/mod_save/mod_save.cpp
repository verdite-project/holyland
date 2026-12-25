// The mod section of the save being written or read (port/include/port/mod_save.h): which mod's map has which number
// now, and what is kept of mods that are not there. The section itself is mod_section.hpp's. The game's thread.
#include "port/mod_save.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "mod_section.hpp"
#include "port/content.h"

extern "C" {
#include "port/mods.h"
#include "port/verdot.h"
}

using port::saves::LyingItem;
using port::saves::ModPlace;
using port::saves::ModSection;

namespace {

// A section as a save has it: read, or (a newer Holyland's) its bytes alone
struct Held {
    ModSection section;
    std::vector<std::uint8_t> unread;

    Held copy() const { return {section.copy(), unread}; }
};

struct Saves {
    Held kept;    // the game being played: what its save had
    Held offered; // the save last read from a file, or written: the next image the game reads is its
    ModSection writing;
    std::vector<std::uint8_t> written; // port_mod_section's
    std::string missing;
};

Saves &saves() {
    static Saves all;
    return all;
}

constexpr int kMaps = 128;

std::string name_of(int map) { // "" when it is the disc's
    const char *mod = port_mods_map_mod(map);
    char number[8];
    if (mod == nullptr)
        return "";
    std::snprintf(number, sizeof(number), "/%03d", map);
    return mod + std::string(number);
}

std::vector<std::string> numbers_now() {
    std::vector<std::string> out;
    for (int map = 0; map < kMaps; map++) {
        if (port_mods_map_mod(map) != nullptr)
            out.push_back(name_of(map) + "=" + std::to_string(map));
    }
    std::sort(out.begin(), out.end());
    return out;
}

// "<mod>/<map>", or the number of one of the disc's
std::string map_text(int map) {
    std::string name = name_of(map);
    return name.empty() ? std::to_string(map) : name;
}

int map_number(const std::string &text) { // -1: it is not there now
    for (int map = 0; map < kMaps; map++) {
        if (map_text(map) == text)
            return map;
    }
    return -1;
}

std::string item_text(int item) {
    const char *name = port_content_item_name(item);
    return name != nullptr ? name : std::to_string(item);
}

// every mods' item and magic and its number, as one number (FNV-1a); "" there are none
std::string item_numbers_now() {
    std::uint64_t hash = 0xCBF29CE484222325u;
    bool any = false;
    const auto add = [&](const std::string &line) {
        any = true;
        for (const char c : line)
            hash = (hash ^ (std::uint8_t)c) * 0x100000001B3u;
    };
    for (int item = PORT_CONTENT_DISC_ITEMS; item < port_content_item_limit(); item++)
        add(item_text(item) + "\n");
    for (int row = 0; row < port_content_magic_limit(); row++) {
        if (const char *name = port_content_magic_name(row); name != nullptr)
            add("magic " + std::to_string(row) + " " + name + "\n");
    }
    if (!any)
        return "";
    char text[20];
    std::snprintf(text, sizeof(text), "%016llx", (unsigned long long)hash);
    return text;
}

// the mod a "<mod>/<name>" is of is one the save names
void note_mod_of(const std::string &name) {
    const std::size_t slash = name.find('/');
    const PortMod *mod = slash != std::string::npos ? port_mods_by_id(name.substr(0, slash).c_str()) : nullptr;
    if (mod != nullptr)
        saves().writing.set_mod({mod->id, mod->name, mod->version});
}

void list_missing() {
    saves().missing.clear();
    for (const auto &mod : saves().offered.section.mods()) {
        const PortMod *now = port_mods_by_id(mod.id.c_str());
        if (now != nullptr && now->applied)
            continue;
        saves().missing += (saves().missing.empty() ? "" : ", ") + (mod.name.empty() ? mod.id : mod.name);
    }
}

} // namespace

void port_mod_save_new_game(void) {
    saves().kept = {};
    port_verdot_load_json(nullptr);
}

int port_mod_save_is_mods_map(int map) {
    return port_mods_map_mod(map) != nullptr;
}

void port_mod_save_begin(void) {
    saves().writing = saves().kept.section.copy();
    saves().writing.forget_numbers();
    saves().writing.set_place(nullptr);
    saves().writing.forget_held();
    // what lies about comes from the game again, but for what could not be put into it
    auto lying = saves().writing.lying();
    std::erase_if(lying, [](const LyingItem &one) {
        return map_number(one.map) >= 0 && port_content_item_number(one.item.c_str()) >= 0;
    });
    saves().writing.set_lying(lying);
}

void port_mod_save_put_map(int map, const PortModMapState *state) {
    std::string name = name_of(map);
    if (name.empty())
        return;
    note_mod_of(name);
    saves().writing.set_map(name, map, *state);
}

void port_mod_save_put_place(const PortModPlace *place) {
    ModPlace named{name_of(place->map), {}, {}};
    std::copy_n(place->position, 3, named.position);
    std::copy_n(place->rotation, 3, named.rotation);
    if (!named.map.empty())
        saves().writing.set_place(&named);
}

void port_mod_save_put_item(int item, const PortModItemState *state) {
    const char *name = port_content_item_name(item);
    if (name == nullptr)
        return;
    saves().writing.set_item(name, state);
    if (state != nullptr)
        note_mod_of(name);
}

void port_mod_save_put_magic(int row, int known) {
    const char *name = port_content_magic_name(row);
    if (name == nullptr)
        return;
    if (known) {
        saves().writing.learn_magic(name);
        note_mod_of(name);
    } else {
        saves().writing.forget_magic(name);
    }
}

void port_mod_save_put_held(PortModHeld where, int item) {
    const char *magic = where == PORT_MOD_HELD_SPELL ? port_content_magic_name(item) : nullptr;
    saves().writing.set_held(where, magic != nullptr ? magic : item_text(item));
}

void port_mod_save_put_lying(const PortModLyingItem *lying) {
    LyingItem one{map_text(lying->map), item_text(lying->item), lying->trigger, {}};
    std::copy_n(lying->record, PORT_MOD_SAVE_RECORD, one.record);
    note_mod_of(one.map);
    note_mod_of(one.item);
    auto all = saves().writing.lying();
    all.push_back(one);
    saves().writing.set_lying(all);
}

void port_mod_save_done(void) {
    if (char *scripts = port_verdot_save_json(); scripts != nullptr) { // (else, no scripts run: what the save had)
        saves().writing.set_scripts(scripts);
        std::free(scripts);
        const std::string all = saves().writing.scripts();
        cJSON *parsed = cJSON_Parse(all.c_str());
        const cJSON *mod;
        cJSON_ArrayForEach(mod, parsed) {
            note_mod_of(std::string(mod->string) + "/");
        }
        cJSON_Delete(parsed);
    }
    saves().writing.forget_idle_mods();
    saves().writing.set_item_numbers(item_numbers_now());
    if (!saves().kept.unread.empty()) { // (what is in it cannot be added to: it is kept whole)
        saves().written = saves().kept.unread;
        saves().offered = saves().kept.copy();
        return;
    }
    saves().written = saves().writing.empty() ? std::vector<std::uint8_t>() : saves().writing.bytes();
    saves().offered = {saves().writing.copy(), {}};
}

void port_mod_save_take(void) {
    saves().kept = saves().offered.copy();
    const std::string scripts = saves().kept.section.scripts();
    port_verdot_load_json(scripts.c_str());
}

int port_mod_save_get_map(int map, PortModMapState *state) {
    auto found = saves().kept.section.map(name_of(map));
    *state = found.value_or(PortModMapState{});
    return found.has_value();
}

int port_mod_save_get_place(PortModPlace *place) {
    auto found = saves().kept.section.place();
    for (int map = 0; found && map < kMaps; map++) {
        if (name_of(map) != found->map)
            continue;
        place->map = map;
        std::copy_n(found->position, 3, place->position);
        std::copy_n(found->rotation, 3, place->rotation);
        return 1;
    }
    return 0;
}

int port_mod_save_get_item(int item, PortModItemState *state) {
    const char *name = port_content_item_name(item);
    auto found = name != nullptr ? saves().kept.section.item(name) : std::nullopt;
    *state = found.value_or(PortModItemState{});
    return found.has_value();
}

int port_mod_save_knows_magic(int row) {
    const char *name = port_content_magic_name(row);
    return name != nullptr && saves().kept.section.knows_magic(name);
}

int port_mod_save_get_held(PortModHeld where) {
    const std::string name = saves().kept.section.held(where);
    if (where == PORT_MOD_HELD_SPELL)
        return name.empty() ? -1 : port_content_magic_row(name.c_str());
    return name.empty() ? -1 : port_content_item_number(name.c_str());
}

int port_mod_save_get_lying(int index, PortModLyingItem *lying) {
    for (const LyingItem &one : saves().kept.section.lying()) {
        lying->map = map_number(one.map);
        lying->item = port_content_item_number(one.item.c_str());
        if (lying->map < 0 || lying->item < 0 || index-- > 0)
            continue;
        lying->trigger = one.trigger;
        std::copy_n(one.record, PORT_MOD_SAVE_RECORD, lying->record);
        return 1;
    }
    return 0;
}

const uint8_t *port_mod_section(size_t *size) {
    *size = saves().written.size();
    return saves().written.empty() ? nullptr : saves().written.data();
}

PortModSectionState port_mod_section_offer(const uint8_t *bytes, size_t size) {
    saves().missing.clear();
    saves().offered = {};
    if (size == 0)
        return PORT_MOD_SECTION_OK;
    auto read = ModSection::read({bytes, size});
    if (!read) {
        saves().offered.unread.assign(bytes, bytes + size);
        return PORT_MOD_SECTION_UNREAD;
    }
    saves().offered.section = std::move(*read);
    list_missing();
    return saves().missing.empty() ? PORT_MOD_SECTION_OK : PORT_MOD_SECTION_MISSING;
}

const char *port_mod_section_missing(void) {
    return saves().missing.c_str();
}

int port_mod_section_same_numbers(void) {
    return saves().offered.unread.empty() && saves().offered.section.numbers() == numbers_now() &&
           saves().offered.section.item_numbers() == item_numbers_now();
}
