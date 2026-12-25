#include "map_changes.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "asset_import.hpp"
#include "cJSON.h"
#include "little_endian.hpp"
#include "map_contents.hpp"
#include "map_export.hpp"
#include "map_file.hpp"
#include "map_json.hpp"

namespace port::map {
namespace {

constexpr int kFormat = 1;
constexpr float kHiddenDown = 100000.0F; // y grows downward: far under any floor, over the same room as before
constexpr int kStartByScript = 2;        // an enemy's "start": not until the map's script starts it

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
using Record = std::pair<ListId, std::size_t>;
using Touched = std::map<Record, std::uint64_t>; // which mods changed each of the map's own records

// Puts a record where and how the game never shows it. Its models stay in use: the game's loader only steps over a
// model that some object uses (Map_BuildModels).
void hide(MapFile &map, ListId list, std::size_t index) {
    const Field &position = *field_named(list, "position");
    const std::span<std::uint8_t> record = map.record(list, index);
    field_set(record, position, 1, field_get(record, position, 1) + kHiddenDown); // (for a save that has it active)
    set_if_there(map, list, index, "starts_off", 1);
    set_if_there(map, list, index, "chance", 0);
    set_if_there(map, list, index, "start", kStartByScript);
    set_if_there(map, list, index, "respawn_distance", 1); // (0 would be the game's usual distance)
}

// A number no record of the list has, from the highest down. 0 (objects: none) when the game looks up the first of them.
std::uint8_t free_id(const MapFile &map, ListId list) {
    std::array<bool, 256> used{};
    const Field &id = *field_named(list, "id");
    for (std::size_t i = 0; i < map.count(list); i++) {
        used[static_cast<std::size_t>(field_get(map.record(list, i), id))] = true;
    }
    for (std::size_t i = 255; i > 0 && list != ListId::objects; i--) {
        if (!used[i]) {
            return static_cast<std::uint8_t>(i);
        }
    }
    return 0;
}

// One mod's changes as they are made
struct Change {
    MapFile &map;
    const MapFile &original;
    DiscFiles &disc;
    Touched &touched;
    std::uint64_t mod; // its bit
    std::vector<ObjectBehaviour> behaviours = {};
};

// `put` done with the map's parts, where models and collision can be added
template <typename Put> Problem with_parts(MapFile &map, Put put) {
    constexpr std::size_t kObjectsBeforeAt = 0x46; // (the map's own: those after them are added, map_file.cpp)
    std::string error;
    auto parts = MapContents::read(map.write(), &error);
    if (!parts) {
        return error;
    }
    if (const Problem problem = put(*parts); !problem.empty()) {
        return problem;
    }
    put16(parts->header, kObjectsBeforeAt, static_cast<std::uint16_t>(map.original_count(ListId::objects)));
    auto with = MapFile::read(parts->write(), &error);
    if (!with) {
        return error;
    }
    map = std::move(*with);
    return "";
}

// A copy of one of the map's own, or of another map's ("copy_of": [map, number]), at the list's end
Problem add_copy_of(Change &change, ListId list, const cJSON *of) {
    const auto name = std::string(list_info(list).name);
    if (cJSON_IsArray(of)) {
        const auto number = whole_number(cJSON_GetArrayItem(of, 0)), index = whole_number(cJSON_GetArrayItem(of, 1));
        if (cJSON_GetArraySize(of) != 2 || !number || !index) {
            return "added " + name + ": \"copy_of\" is not [map, number]";
        }
        return with_parts(change.map, [&](MapContents &parts) {
            return import_record(change.disc, parts, list, static_cast<int>(*number), *index);
        });
    }
    const auto index = whole_number(of);
    if (!index || *index >= change.original.count(list)) {
        return "added " + name + ": \"copy_of\" names none of the map's";
    }
    change.map.add_copy(list, *index);
    return "";
}

// A record's fields as the mod has them; an enemy made another kind no longer has the place its old kind is loaded into
Problem set_record(MapFile &map, ListId list, std::size_t index, const cJSON *entry, std::initializer_list<std::string_view> others) {
    if (list != ListId::enemies) {
        return set_fields(map, list, index, entry, others);
    }
    const Field &kind = *field_named(list, "kind");
    const double before = field_get(map.record(list, index), kind);
    const Problem problem = set_fields(map, list, index, entry, others);
    if (field_get(map.record(list, index), kind) != before) {
        use_any_place(map.record(list, index));
    }
    return problem;
}

Problem add(Change &change, ListId list, const cJSON *entry) {
    MapFile &map = change.map;
    if (map.count(list) >= list_info(list).room) {
        return "more than the game's " + std::to_string(list_info(list).room) + " " + std::string(list_info(list).name);
    }
    const std::uint8_t id = free_id(map, list);
    if (const Problem problem = add_copy_of(change, list, cJSON_GetObjectItemCaseSensitive(entry, "copy_of")); !problem.empty()) {
        return problem;
    }
    const std::size_t index = map.count(list) - 1;
    set_if_there(map, list, index, "id", id);
    for (const Field &field : list_info(list).fields) {
        if (field.name.ends_with("_script")) {
            field_set(map.record(list, index), field, 0, 0);
        }
    }
    if (const Problem problem = take_behaviour(list, index, entry, change.behaviours); !problem.empty()) {
        return problem;
    }
    return set_record(map, list, index, entry, {"copy_of", "behaviour"});
}

using EachList = Problem (*)(Change &, ListId, const cJSON *);

// `each` for every list named in a part of the file ("changed")
Problem for_lists(Change &change, const cJSON *part, EachList each) {
    const cJSON *entries = nullptr;
    cJSON_ArrayForEach(entries, part) {
        const auto list = entries->string != nullptr ? list_named(entries->string) : std::nullopt;
        if (!list) {
            return "it has no list \"" + std::string(entries->string != nullptr ? entries->string : "") + "\"";
        }
        if (const Problem problem = each(change, *list, entries); !problem.empty()) {
            return problem;
        }
    }
    return "";
}

Problem change_all(Change &change, ListId list, const cJSON *entries) {
    const cJSON *fields = nullptr;
    cJSON_ArrayForEach(fields, entries) {
        const auto index = whole_number(fields->string);
        if (!index || *index >= change.original.count(list)) {
            return "the map has no " + std::string(list_info(list).name) + " \"" +
                   (fields->string != nullptr ? fields->string : "") + "\"";
        }
        change.touched[{list, *index}] |= change.mod;
        if (const Problem problem = take_behaviour(list, *index, fields, change.behaviours); !problem.empty()) {
            return problem;
        }
        if (const Problem problem = set_record(change.map, list, *index, fields, {"behaviour"}); !problem.empty()) {
            return problem;
        }
    }
    return "";
}

Problem remove_all(Change &change, ListId list, const cJSON *entries) {
    const cJSON *entry = nullptr;
    cJSON_ArrayForEach(entry, entries) {
        const auto index = whole_number(entry);
        if (!list_info(list).grows || !index || *index >= change.original.count(list)) {
            return "removed " + std::string(list_info(list).name) + ": not one of the map's that can be removed";
        }
        change.touched[{list, *index}] |= change.mod;
        hide(change.map, list, *index);
    }
    return "";
}

Problem add_all(Change &change, ListId list, const cJSON *entries) {
    if (!list_info(list).grows) {
        return "nothing can be added to " + std::string(list_info(list).name);
    }
    const cJSON *entry = nullptr;
    cJSON_ArrayForEach(entry, entries) {
        if (const Problem problem = add(change, list, entry); !problem.empty()) {
            return problem;
        }
    }
    return "";
}

// The models of items the map had none of
Problem add_item_models(Change &change) {
    const std::set<int> before = lying_items(change.original, change.disc);
    for (const int item : lying_items(change.map, change.disc)) {
        if (before.contains(item)) {
            continue;
        }
        const Problem problem = with_parts(change.map, [&](MapContents &parts) { return import_item_model(change.disc, parts, item); });
        if (!problem.empty()) {
            return problem;
        }
    }
    return "";
}

std::size_t in_memory(std::size_t file_size) {
    return (file_size + MapFile::kFileStep - 1) / MapFile::kFileStep * MapFile::kFileStep;
}

// Whether the map can grow so and be in memory with each map its rooms lead to. A neighbour may be changed as well, so
// each takes at most half of what is left.
bool fits_beside_neighbours(Change &change) {
    constexpr std::size_t kLinkAt = 0x3A, kLinkSize = 0x10, kLinkMapAt = 0x0C, kNoLink = 0xFF;
    const Blob file = change.map.write();
    const std::size_t before = in_memory(change.original.write().size()), now = in_memory(file.size());
    if (now <= before || now <= MapFile::kFileRoom) {
        return true;
    }
    const auto parts = MapContents::read(file, nullptr);
    if (!parts || now > MapFile::kLargestFile) {
        return false;
    }
    for (std::size_t room = 0; room < change.map.count(ListId::rooms); room++) {
        const std::size_t link = change.map.record(ListId::rooms, room)[kLinkAt];
        if (link == kNoLink || (link + 1) * kLinkSize > parts->links.size()) {
            continue;
        }
        std::array<char, 16> name{};
        std::snprintf(name.data(), name.size(), "%03u.map", static_cast<unsigned>(get16(parts->links, link * kLinkSize + kLinkMapAt)));
        const std::size_t beside = before + in_memory(change.disc.file(name.data()).size());
        if (beside > MapFile::kFilesRoom || now - before > (MapFile::kFilesRoom - beside) / 2) {
            return false;
        }
    }
    return true;
}

Problem apply(Change &change, const std::string &fingerprint, const MapChanges &changes, const MapGame &game) {
    const Json root(cJSON_ParseWithLength(changes.json, changes.size), &cJSON_Delete);
    const cJSON *made_from = cJSON_GetObjectItemCaseSensitive(root.get(), "made_from");
    const auto format = whole_number(cJSON_GetObjectItemCaseSensitive(root.get(), "format"));

    if (!cJSON_IsObject(root.get())) {
        return "not valid JSON";
    }
    if (format != kFormat) {
        return "made for another Holyland (its \"format\" is not " + std::to_string(kFormat) + ")";
    }
    if (!cJSON_IsString(made_from) || fingerprint != made_from->valuestring) {
        return "made from another copy of this map";
    }
    if (const Problem problem = number_items(root.get(), game.item_number, game.creature_number); !problem.empty()) {
        return problem;
    }
    constexpr std::array<std::pair<const char *, EachList>, 3> kParts = {
        {{"changed", change_all}, {"removed", remove_all}, {"added", add_all}}};
    for (const auto &[name, each] : kParts) {
        const cJSON *part = cJSON_GetObjectItemCaseSensitive(root.get(), name);
        if (const Problem problem = for_lists(change, part, each); !problem.empty()) {
            return problem;
        }
    }
    if (const Problem problem = add_item_models(change); !problem.empty()) {
        return problem;
    }
    if (change.map.work_bytes() > MapFile::kWorkRoom) {
        return "more than the game has memory for";
    }
    if (!fits_beside_neighbours(change)) {
        return "its new objects make the map larger than the game has room for beside the next one";
    }
    return "";
}

// Which earlier mods changed what `mod` did
std::uint64_t replaced_by(const Touched &before, const Touched &after, std::uint64_t mod) {
    std::uint64_t replaced = 0;
    for (const auto &[record, mods] : after) {
        const auto earlier = before.find(record);
        if ((mods & mod) != 0 && earlier != before.end()) {
            replaced |= earlier->second;
        }
    }
    return replaced;
}

} // namespace
} // namespace port::map

unsigned char *map_changes_apply(const unsigned char *map, size_t size, MapChanges *changes, int count,
                                 const MapGame *game, size_t *out_size) {
    using namespace port::map;
    const std::span<const std::uint8_t> bytes(map, size);
    std::string error;
    const auto original = MapFile::read(bytes, &error);

    if (!original) {
        std::fprintf(stderr, "[mods] the map cannot be changed: %s\n", error.c_str());
        return nullptr;
    }
    const std::string fingerprint = map_fingerprint(bytes);
    MapFile changed = *original;
    Touched touched;
    DiscFiles disc(game->read_disc);
    bool any = false;
    for (int i = 0; i < count && i < MAP_CHANGES_MAX; i++) {
        MapFile with = changed;
        Touched touched_with = touched;
        const std::uint64_t mod = std::uint64_t{1} << i;
        Change change{with, *original, disc, touched_with, mod};
        const Problem problem = apply(change, fingerprint, changes[i], *game);
        changes[i].applied = problem.empty();
        changes[i].replaces = 0;
        if (!problem.empty()) {
            std::fprintf(stderr, "[mods]   %s: its map changes are left out: %s\n", changes[i].mod, problem.c_str());
            continue;
        }
        changes[i].replaces = replaced_by(touched, touched_with, mod);
        for (const ObjectBehaviour &behaviour : change.behaviours) {
            if (game->object_behaviour != nullptr) {
                game->object_behaviour(changes[i].mod, changes[i].map, static_cast<int>(behaviour.object), behaviour.script.c_str());
            }
        }
        changed = std::move(with);
        touched = std::move(touched_with);
        any = true;
    }
    if (!any) {
        return nullptr;
    }
    const std::vector<std::uint8_t> file = changed.write();
    auto *out = static_cast<unsigned char *>(std::malloc(file.size())); // (for mods.c, in C)
    if (out != nullptr) {
        std::memcpy(out, file.data(), file.size());
        *out_size = file.size();
    }
    return out;
}

unsigned char *map_item_model(MapReadDisc read_disc, int kind, size_t *out_size) {
    using namespace port::map;
    DiscFiles disc(read_disc);
    const auto found = kind >= 0 && kind < 0x8000 ? item_model(disc, static_cast<std::uint16_t>(kind)) : std::nullopt;
    const std::size_t size = found ? found->model.size() + found->textures.size() : 0;
    auto *out = size != 0 ? static_cast<unsigned char *>(std::malloc(size)) : nullptr;
    if (out != nullptr) {
        std::copy(found->model.begin(), found->model.end(), out);
        std::copy(found->textures.begin(), found->textures.end(), out + found->model.size());
        *out_size = size;
    }
    return out;
}
