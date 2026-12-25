#include "map_json.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <span>

namespace port::map {
namespace {

Problem set_field(std::span<std::uint8_t> record, const Field &field, const cJSON *value) {
    if (field.count == 1) {
        return cJSON_IsNumber(value) && field_set(record, field, 0, value->valuedouble) ? "" : "a value it cannot hold";
    }
    if (!cJSON_IsArray(value) || cJSON_GetArraySize(value) != field.count) {
        return "wants " + std::to_string(field.count) + " numbers";
    }
    for (int i = 0; i < field.count; i++) {
        const cJSON *number = cJSON_GetArrayItem(value, i);
        if (!cJSON_IsNumber(number) || !field_set(record, field, static_cast<std::size_t>(i), number->valuedouble)) {
            return "a value it cannot hold";
        }
    }
    return "";
}

// A number to take the place of `instead`, under its name
cJSON *named_number(const cJSON *instead, int number) {
    cJSON *out = cJSON_CreateNumber(number);
    if (out != nullptr && instead->string != nullptr) {
        const std::size_t size = std::strlen(instead->string) + 1;
        out->string = static_cast<char *>(cJSON_malloc(size));
        if (out->string != nullptr) {
            std::memcpy(out->string, instead->string, size);
        }
    }
    return out;
}

} // namespace

std::string name_of(ListId list, std::size_t index) {
    return std::string(list_info(list).name) + " " + std::to_string(index);
}

std::optional<std::size_t> whole_number(const char *text) {
    if (text == nullptr || *text == 0 || std::strlen(text) > 6 || std::strspn(text, "0123456789") != std::strlen(text)) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::strtoul(text, nullptr, 10));
}

std::optional<std::size_t> whole_number(const cJSON *item) {
    if (!cJSON_IsNumber(item) || item->valuedouble < 0 || item->valuedouble > 65535 ||
        item->valuedouble != static_cast<double>(static_cast<int>(item->valuedouble))) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(item->valuedouble);
}

Problem number_items(cJSON *json, ItemNumber item_number, ItemNumber creature_number) {
    constexpr int kMostDepth = 8; // (a record's params are four deep)
    // what a part of the JSON holds: anything, a record's params (each one an item), or enemies (their "kind" a creature)
    enum class Under { any, params, enemies };
    const auto key_is = [](const cJSON *item, const char *key) { return item->string != nullptr && std::strcmp(item->string, key) == 0; };
    const std::function<Problem(cJSON *, Under, int)> walk = [&](cJSON *parent, Under under, int depth) -> Problem {
        for (cJSON *item = parent->child; item != nullptr;) {
            cJSON *const next = item->next;
            const bool is_item = under == Under::params || key_is(item, "item");
            const bool is_kind = under == Under::enemies && key_is(item, "kind");
            if (is_kind && cJSON_IsString(item)) {
                const std::string name = item->valuestring;
                const int number = creature_number != nullptr ? creature_number(name.c_str()) : -1;
                if (number < 0) {
                    return "there is no kind of creature \"" + name + "\": the mod that has it is not on";
                }
                cJSON_ReplaceItemViaPointer(parent, item, named_number(item, number));
            } else if (is_item && cJSON_IsString(item)) {
                const std::string name = item->valuestring;
                const int number = item_number(name.c_str());
                if (number < 0) {
                    return "there is no item \"" + name + "\": the mod that has it is not on";
                }
                cJSON_ReplaceItemViaPointer(parent, item, named_number(item, number));
            } else if (item->child != nullptr && depth < kMostDepth) {
                const Under inside = key_is(item, "params")    ? Under::params
                                     : key_is(item, "enemies") ? Under::enemies
                                     : under == Under::params  ? Under::any
                                                               : under;
                if (Problem problem = walk(item, inside, depth + 1); !problem.empty()) {
                    return problem;
                }
            }
            item = next;
        }
        return "";
    };
    return json != nullptr ? walk(json, Under::any, 0) : "";
}

void set_if_there(MapFile &map, ListId list, std::size_t index, std::string_view name, double value) {
    if (const Field *field = field_named(list, name)) {
        field_set(map.record(list, index), *field, 0, value);
    }
}

Problem set_fields(MapFile &map, ListId list, std::size_t index, const cJSON *fields,
                   std::initializer_list<std::string_view> passed_over) {
    if (!cJSON_IsObject(fields)) {
        return name_of(list, index) + " is not an object of fields";
    }
    const cJSON *value = nullptr;
    cJSON_ArrayForEach(value, fields) {
        const std::string_view name = value->string;
        if (std::find(passed_over.begin(), passed_over.end(), name) != passed_over.end()) {
            continue;
        }
        const Field *field = field_named(list, name);
        if (field == nullptr || !field->editable) {
            return name_of(list, index) + " has no field \"" + std::string(name) + "\" to change";
        }
        if (const Problem problem = set_field(map.record(list, index), *field, value); !problem.empty()) {
            return name_of(list, index) + ", " + std::string(name) + ": " + problem;
        }
        if (name == "position") {
            set_if_there(map, list, index, "shown_from", 0); // (the rooms that saw it where it was)
        }
    }
    return "";
}

Problem take_behaviour(ListId list, std::size_t index, const cJSON *fields, std::vector<ObjectBehaviour> &into) {
    const cJSON *behaviour = cJSON_GetObjectItemCaseSensitive(fields, "behaviour");
    if (behaviour == nullptr) {
        return "";
    }
    if (list != ListId::objects) {
        return name_of(list, index) + ": only objects have a \"behaviour\"";
    }
    const std::string_view path = cJSON_IsString(behaviour) ? behaviour->valuestring : "";
    const bool in_folder = !path.empty() && path.front() != '/' && path.find('\\') == std::string_view::npos &&
                           path.find(':') == std::string_view::npos && path != ".." && !path.starts_with("../") &&
                           path.find("/../") == std::string_view::npos && !path.ends_with("/..");
    if (!in_folder || !path.ends_with(".gd")) {
        return name_of(list, index) + ": \"behaviour\" is not a script's path in the mod's folder";
    }
    std::erase_if(into, [&](const ObjectBehaviour &b) { return b.object == index; });
    into.push_back({index, std::string(path)});
    return "";
}

} // namespace port::map
