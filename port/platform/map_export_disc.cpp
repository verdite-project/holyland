#include "port/map_export.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <string_view>

#include "cJSON.h"
#include "little_endian.hpp"
#include "creature_gltf.hpp"
#include "map_export.hpp"
#include "port/automap.h"
#include "port/own_text.h"
#include "port/teleport.h"

extern "C" {
#include "port/platform.h"
}

namespace {

using namespace port::map;

constexpr std::size_t kObjectKindSize = 0x80, kItemSize = 0x40;
constexpr int kNameCodes = 24; // an item's name, at the start of its record

// A member of the disc's archive; empty when it is not there or cannot be read
std::vector<std::uint8_t> member(const char *name) {
    std::uint32_t lsn = 0, size = 0;
    if (!port_disc_find_member(name, &lsn, &size)) {
        return {};
    }
    const std::uint32_t sectors = (size + DISC_SECTOR_SIZE - 1) / DISC_SECTOR_SIZE;
    std::vector<std::uint8_t> bytes(std::size_t{sectors} * DISC_SECTOR_SIZE);
    if (!port_disc_read(lsn, sectors, bytes.data())) {
        return {};
    }
    bytes.resize(size);
    return bytes;
}

// The game's text at `at`, up to its end mark or `most` codes
std::string game_text(Bytes file, std::size_t at, int most) {
    std::vector<unsigned short> codes;
    for (; static_cast<int>(codes.size()) < most && at + 2 <= file.size() && get16(file, at) != 0xFFFF; at += 2) {
        codes.push_back(get16(file, at));
    }
    std::string text(codes.size() * GAME_TEXT_CODE_BYTES + 1, '\0');
    text.resize(port_game_text(codes.data(), static_cast<int>(codes.size()), text.data(), text.size()));
    return text;
}

// font.txc: a table of offsets, message n's at n + 1
std::string message(Bytes messages, std::size_t id) {
    constexpr std::size_t kMost = 0x1FFF;
    if (id == 0 || id >= kMost || messages.size() < (kMost + 1) * 4) {
        return {};
    }
    const std::size_t at = get32(messages, (id + 1) * 4);
    return at != 0 ? game_text(messages, at, 64) : std::string();
}

// What a kind of object does (decomp: map_object/map_object_tables.c's handlers), for the editor's lists
const char *object_type(std::uint8_t behaviour) {
    static constexpr std::pair<std::uint8_t, const char *> kTypes[] = {
        {1, "Door"}, {2, "Door"}, {3, "Remains"}, {4, "Chest"}, {6, "Door"}, {8, "Switch"}, {9, "Light"},
        {11, "Thing to Examine"}, {12, "Symbol of Passage"}, {13, "Pedestal"}, {14, "Sinking Platform"}, {15, "Ladder"},
        {16, "Trap"}, {17, "Door"}, {18, "Pitfall"}, {19, "Socket"}, {20, "Save Point"}, {21, "Container"},
        {30, "Switch"}, {31, "Fading Object"}};
    for (const auto &[number, name] : kTypes) {
        if (number == behaviour) {
            return name;
        }
    }
    return nullptr;
}

void name_objects(const MapFile &map, MapNames &names) {
    constexpr std::uint32_t kJointed = 0x100;
    const std::vector<std::uint8_t> kinds = member("param/obj.prm"), messages = member("font.txc");
    const Field &kind_field = *field_named(ListId::objects, "kind");
    for (std::size_t i = 0; i < map.count(ListId::objects); i++) {
        const auto kind = static_cast<int>(field_get(map.record(ListId::objects, i), kind_field));
        const std::size_t at = static_cast<std::size_t>(kind) * kObjectKindSize;
        const bool known = at + kObjectKindSize <= kinds.size();
        names.object_is_jointed.push_back(known && (get32(kinds, at) & kJointed) != 0);
        if (known) {
            names.object_kinds[kind] = message(messages, get16(kinds, at + 0x68));
            if (const char *type = object_type(kinds[at])) {
                names.object_types[kind] = type;
            }
        }
    }
}

// A person's name ends his page of the Recollection screen: 50 messages a page, page n record (or model) 100 + n's
std::string person_name(Bytes messages, int kind, int model) {
    constexpr int kFirst = 100, kPages = 99, kFirstMessage = 3000, kPageMessages = 50;
    for (const int page : {kind - kFirst, model - kFirst}) {
        if (page >= 0 && page < kPages) {
            std::string name = message(messages, static_cast<std::size_t>(kFirstMessage + page * kPageMessages + 49));
            if (!name.empty()) {
                return name;
            }
        }
    }
    return port_own_text("Person");
}

void name_enemies(const MapFile &map, MapNames &names) {
    constexpr std::size_t kEnemyKindSize = 0x450;
    constexpr int kPerson = 15;
    const std::vector<std::uint8_t> kinds = member("param/chr.prm"), messages = member("font.txc");
    const Field &kind_field = *field_named(ListId::enemies, "kind");
    for (std::size_t i = 0; i < map.count(ListId::enemies); i++) {
        const auto kind = static_cast<int>(field_get(map.record(ListId::enemies, i), kind_field));
        const char *name = Automap_CreatureName(kind);
        const std::size_t at = static_cast<std::size_t>(kind) * kEnemyKindSize;
        if (name != nullptr) {
            names.enemy_kinds[kind] = name;
        } else if (at + kEnemyKindSize <= kinds.size() && kinds[at + 2] == kPerson) {
            names.enemy_kinds[kind] = person_name(messages, kind, get16(kinds, at));
        } else {
            names.enemy_kinds[kind] = "";
        }
    }
}

void name_items(const MapFile &map, MapNames &names) {
    const std::vector<std::uint8_t> items = member("param/item_nam.prm");
    const std::vector<int> kinds = item_model_kinds(map);
    const std::set<int> models(kinds.begin(), kinds.end());
    for (std::size_t i = 0; (i + 1) * kItemSize <= items.size(); i++) {
        const std::string name = game_text(items, i * kItemSize, kNameCodes);
        if (name.empty() || name == "None") {
            continue;
        }
        names.items[static_cast<int>(i)] = name;
        if (models.count(get16(items, i * kItemSize + 0x30)) != 0) {
            names.lying_items.push_back(static_cast<int>(i));
        }
    }
}

bool write_file(const std::filesystem::path &path, std::span<const char> bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    if (!out) {
        std::fprintf(stderr, "[map] cannot write %s\n", reinterpret_cast<const char *>(path.u8string().c_str()));
        return false;
    }
    return true;
}

bool export_list(const std::filesystem::path &dir) {
    const std::unique_ptr<cJSON, decltype(&cJSON_Delete)> list(cJSON_CreateArray(), cJSON_Delete);
    for (int i = 0; i < port_teleport_map_count(); i++) {
        const int map = port_teleport_map(i);
        cJSON *one = cJSON_CreateObject();
        cJSON_AddNumberToObject(one, "map", map);
        cJSON_AddStringToObject(one, "title", port_own_text(port_teleport_map_name(map)));
        cJSON_AddItemToArray(list.get(), one);
    }
    const std::unique_ptr<char, decltype(&cJSON_free)> text(cJSON_Print(list.get()), cJSON_free);
    return text && write_file(dir / "maps.json", std::string_view(text.get()));
}

bool export_map(int number, const std::filesystem::path &dir) {
    char name[16];
    std::snprintf(name, sizeof(name), "%03d.map", number);
    const std::vector<std::uint8_t> file = member(name);
    std::string error = "it is not on the disc";
    const auto map = file.empty() ? std::nullopt : MapFile::read(file, &error);
    if (!map) {
        std::fprintf(stderr, "[map] %s cannot be exported: %s\n", name, error.c_str());
        return false;
    }
    MapNames names;
    names.map = number;
    names.title = port_own_text(port_teleport_map_name(number));
    name_objects(*map, names);
    name_enemies(*map, names);
    name_items(*map, names);
    const Models models = map_models(*map, names.object_is_jointed);
    const std::vector<std::uint8_t> glb = export_glb(models);
    if (!write_file(dir / "map.glb", {reinterpret_cast<const char *>(glb.data()), glb.size()}) ||
        !write_file(dir / "map.json", export_json(*map, file, names))) {
        return false;
    }
    std::fprintf(stderr, "[map] %s exported: %zu models, %zu pictures\n", name, models.models.size(),
                 models.pictures.size());
    return true;
}

// A kind of creature (param/chr.prm's record `kind`) as creature_NNN.glb (port/map_file/creature_gltf.hpp) and
// creature_NNN.json: which of its motions each of its actions plays, as a mod's "actions" say it
bool export_creature(int kind, const std::filesystem::path &dir) {
    constexpr std::size_t kRecord = 0x450, kMotionsAt = 0x60, kActions = 0x20;
    const std::vector<std::uint8_t> params = member("param/chr.prm");
    if (params.size() < (static_cast<std::size_t>(kind) + 1) * kRecord) {
        std::fprintf(stderr, "[map] creature %d cannot be exported: param/chr.prm has no such kind\n", kind);
        return false;
    }
    const Bytes record = Bytes(params).subspan(static_cast<std::size_t>(kind) * kRecord, kRecord);
    char name[24];
    std::snprintf(name, sizeof(name), "chr/c%04d.chr", get16(record, 0));
    const std::vector<std::uint8_t> file = member(name);
    std::string error = "it is not on the disc";
    const auto creature = file.empty() ? std::nullopt : read_creature(file, &error);
    if (!creature) {
        std::fprintf(stderr, "[map] creature %d (%s) cannot be exported: %s\n", kind, name, error.c_str());
        return false;
    }
    const std::unique_ptr<cJSON, decltype(&cJSON_Delete)> json(cJSON_CreateObject(), cJSON_Delete);
    cJSON_AddNumberToObject(json.get(), "like", kind);
    cJSON *actions = cJSON_AddObjectToObject(json.get(), "actions");
    for (std::size_t action = 0; action < kActions; action++) {
        const std::size_t motion = record[kMotionsAt + action];
        if (motion < creature->motions.size()) {
            cJSON_AddStringToObject(actions, std::to_string(action).c_str(), creature->motions[motion].name.c_str());
        }
    }
    const std::unique_ptr<char, decltype(&cJSON_free)> text(cJSON_Print(json.get()), cJSON_free);
    const std::vector<std::uint8_t> glb = export_creature_glb(*creature);
    char stem[24];
    std::snprintf(stem, sizeof(stem), "creature_%03d", kind);
    if (!text || !write_file(dir / (std::string(stem) + ".glb"), {reinterpret_cast<const char *>(glb.data()), glb.size()}) ||
        !write_file(dir / (std::string(stem) + ".json"), std::string_view(text.get()))) {
        return false;
    }
    std::fprintf(stderr, "[map] creature %d (%s) exported: %zu parts, %zu motions, %zu pictures\n", kind, name,
                 creature->parts.size(), creature->motions.size(), creature->pictures.size());
    return true;
}

} // namespace

int port_map_export(const char *request) {
    const std::string_view text(request);
    const std::size_t colon = text.find(':');
    if (colon == std::string_view::npos || colon + 1 == text.size()) {
        std::fprintf(stderr, "[map] --map-export wants MAP:FOLDER, list:FOLDER or creatureN:FOLDER, not \"%s\"\n", request);
        return 0;
    }
    const std::string what(text.substr(0, colon)), dir(text.substr(colon + 1));
    const std::filesystem::path folder(std::u8string(dir.begin(), dir.end()));
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (error) {
        std::fprintf(stderr, "[map] cannot make the folder %s: %s\n", dir.c_str(), error.message().c_str());
        return 0;
    }
    if (what == "list") {
        return export_list(folder);
    }
    if (what.rfind("creature", 0) == 0) {
        char *end = nullptr;
        const long kind = std::strtol(what.c_str() + 8, &end, 10);
        if (end == what.c_str() + 8 || *end != '\0' || kind < 0 || kind > 255) {
            std::fprintf(stderr, "[map] --map-export wants creatureN:FOLDER with N one of the game's kinds, 0 to 255\n");
            return 0;
        }
        return export_creature(static_cast<int>(kind), folder);
    }
    char *end = nullptr;
    const long number = std::strtol(what.c_str(), &end, 10);
    if (end == what.c_str() || *end != '\0' || number < 0 || number > 999) {
        std::fprintf(stderr, "[map] --map-export wants a map's number or \"list\", not \"%s\"\n", what.c_str());
        return 0;
    }
    return export_map(static_cast<int>(number), folder);
}
