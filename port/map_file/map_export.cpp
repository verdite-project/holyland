#include "map_export.hpp"

#include <algorithm>
#include <limits>
#include <memory>
#include <cmath>
#include <utility>

#include "cJSON.h"
#include "glb_write.hpp"
#include "little_endian.hpp"
#include "port/sha256.hpp"


namespace port::map {
namespace {

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

std::string text_of(const cJSON *json) {
    const std::unique_ptr<char, decltype(&cJSON_free)> text(cJSON_PrintUnformatted(json), cJSON_free);
    return text ? std::string(text.get()) : std::string();
}

cJSON *add_to(cJSON *array, cJSON *item) {
    cJSON_AddItemToArray(array, item);
    return item;
}

void add_text(cJSON *object, std::string_view name, const std::string &text) {
    cJSON_AddStringToObject(object, std::string(name).c_str(), text.c_str());
}

void add_number(cJSON *object, const char *name, std::size_t value) {
    cJSON_AddNumberToObject(object, name, static_cast<double>(value));
}

// ---- map.json --------------------------------------------------------------------------------------------------------
const char *type_name(FieldType type) {
    switch (type) {
    case FieldType::f32: return "f32";
    case FieldType::u8: return "u8";
    case FieldType::s16: return "s16";
    case FieldType::u16: return "u16";
    case FieldType::bits: return "bits";
    }
    return "";
}

cJSON *fields_json(const ListInfo &info) {
    cJSON *out = cJSON_CreateArray();
    for (const Field &field : info.fields) {
        cJSON *one = add_to(out, cJSON_CreateObject());
        add_text(one, "name", std::string(field.name));
        add_text(one, "type", type_name(field.type));
        add_number(one, "count", field.count);
        cJSON_AddBoolToObject(one, "editable", field.editable);
        if (field.type == FieldType::bits) {
            add_number(one, "width", field.width);
        }
    }
    return out;
}

cJSON *record_json(Bytes record, const ListInfo &info) {
    cJSON *out = cJSON_CreateObject();
    for (const Field &field : info.fields) {
        const std::string name(field.name);
        if (field.count == 1) {
            cJSON_AddNumberToObject(out, name.c_str(), field_get(record, field));
            continue;
        }
        cJSON *values = cJSON_AddArrayToObject(out, name.c_str());
        for (std::size_t i = 0; i < field.count; i++) {
            add_to(values, cJSON_CreateNumber(field_get(record, field, i)));
        }
    }
    return out;
}

// What map.glb's nodes a record is shown with
void add_shown(cJSON *record, const MapNames &names, ListId list, std::size_t index) {
    constexpr int kNone = 0xFFFF;
    const int model = cJSON_GetObjectItem(record, "model")->valueint;
    const int collision = cJSON_GetObjectItem(record, "collision")->valueint;
    const bool room = list == ListId::rooms;
    const bool jointed = !room && index < names.object_is_jointed.size() && names.object_is_jointed[index];
    const std::string models = room ? "room_" : jointed ? "jointed_" : "plain_";
    add_text(record, "model_node", model == kNone ? "" : models + std::to_string(model));
    add_text(record, "collision_node",
             collision == kNone ? "" : (room ? "room_collision_" : "object_collision_") + std::to_string(collision));
}

cJSON *names_json(const std::map<int, std::string> &names) {
    cJSON *out = cJSON_CreateObject();
    for (const auto &[number, name] : names) {
        add_text(out, std::to_string(number), name);
    }
    return out;
}

} // namespace

std::vector<std::uint8_t> export_glb(const Models &models) {
    GlbWriter glb;
    for (const Picture &picture : models.pictures) {
        glb.add_picture(picture);
    }
    for (const Model &model : models.models) {
        glb.add_model(model);
    }
    return glb.finish();
}

std::string export_json(const MapFile &map, std::span<const std::uint8_t> file, const MapNames &names) {
    const Json root(cJSON_CreateObject(), cJSON_Delete);
    add_number(root.get(), "format", 1);
    cJSON_AddNumberToObject(root.get(), "map", names.map);
    add_text(root.get(), "title", names.title);
    add_text(root.get(), "made_from", map_fingerprint(file));
    cJSON *all_names = cJSON_AddObjectToObject(root.get(), "names");
    cJSON_AddItemToObject(all_names, "objects", names_json(names.object_kinds));
    cJSON_AddItemToObject(all_names, "object_types", names_json(names.object_types));
    cJSON_AddItemToObject(all_names, "enemies", names_json(names.enemy_kinds));
    cJSON_AddItemToObject(all_names, "items", names_json(names.items));
    cJSON_AddItemToObject(root.get(), "lying_items",
                          cJSON_CreateIntArray(names.lying_items.data(), static_cast<int>(names.lying_items.size())));

    cJSON *lists = cJSON_AddObjectToObject(root.get(), "lists");
    for (std::size_t i = 0; i < kListCount; i++) {
        const auto list = static_cast<ListId>(i);
        const ListInfo &info = list_info(list);
        cJSON *out = cJSON_AddObjectToObject(lists, std::string(info.name).c_str());
        add_number(out, "room", info.room);
        cJSON_AddBoolToObject(out, "grows", info.grows);
        cJSON_AddItemToObject(out, "fields", fields_json(info));
        cJSON *records = cJSON_AddArrayToObject(out, "records");
        for (std::size_t index = 0; index < map.count(list); index++) {
            cJSON *record = add_to(records, record_json(map.record(list, index), info));
            if (list == ListId::rooms || list == ListId::objects) {
                add_shown(record, names, list, index);
            }
        }
    }
    return text_of(root.get());
}

std::vector<int> item_model_kinds(const MapFile &map) {
    constexpr std::size_t kRoomsAt = 0x17C0, kFlagBlock = 0x40, kLinks = 0x200, kKinds = 32;
    const auto head = map.bytes_at(0, 0x50);
    std::vector<int> out;
    if (!head) {
        return out;
    }
    std::size_t at = kRoomsAt + get16(*head, 0x3E) * kFlagBlock + kLinks;
    for (const auto &[list, count_at] : {std::pair{ListId::rooms, 0x3CU}, std::pair{ListId::objects, 0x40U},
                                         std::pair{ListId::enemies, 0x42U}, std::pair{ListId::items, 0x44U}}) {
        at += get16(*head, count_at) * list_info(list).record_size;
    }
    const auto kinds = map.bytes_at(at, kKinds * 2);
    for (std::size_t i = 0; kinds && i < kKinds && get16(*kinds, i * 2) != 0xFFFF; i++) {
        out.push_back(get16(*kinds, i * 2));
    }
    return out;
}

std::string map_fingerprint(std::span<const std::uint8_t> file) {
    Sha256Hasher hasher;
    hasher.add({reinterpret_cast<const char *>(file.data()), file.size()});
    return to_hex(hasher.finish());
}

} // namespace port::map
