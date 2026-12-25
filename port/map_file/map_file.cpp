#include "map_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

#include "little_endian.hpp"

namespace port::map {
namespace {

// ---- The file's layout (decomp: Map_ParseFile, MapSlotUnk08) ------------------------------------------------------
constexpr std::size_t kHeaderSize = 0x80;
constexpr std::size_t kLightsAt = 0x480;
constexpr std::size_t kLightCount = 32;
constexpr std::size_t kRoomsAt = 0x17C0; // the end of the fixed parts
constexpr std::size_t kFlagBlockSize = 0x40;
constexpr std::size_t kLinksSize = 0x200;     // 32 links to other maps
constexpr std::size_t kItemTablesSize = 0x50; // the item models' kinds, then the item groups' thresholds

constexpr std::size_t kRoomCountAt = 0x3C;
constexpr std::size_t kFlagBlockCountAt = 0x3E;
constexpr std::size_t kObjectCountAt = 0x40;
constexpr std::size_t kEnemyCountAt = 0x42;
constexpr std::size_t kItemCountAt = 0x44;
// Not the game's: 0 in every map of the disc. How many objects the map had before mods added some, for
// game/map_additions.c (0: none added).
constexpr std::size_t kObjectsBeforeAt = 0x46;
constexpr std::size_t kObjectsKept = 4; // of the game's 512 objects a map, those whose saved state that file uses

constexpr std::size_t kSoundBankOffsetAt = 0x28;
// the header's offsets into the rest of the file; 0: that part is not there
constexpr std::array<std::size_t, 12> kOffsetsAt = {0x04, 0x08, 0x0C, 0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x4C, 0x00};
// the sound bank's own two offsets from the start of the file
constexpr std::array<std::size_t, 2> kSoundBankOffsets = {0x04, 0x0C};

void put(std::span<std::uint8_t> b, std::size_t at, std::uint64_t value, std::size_t size) {
    for (std::size_t i = 0; i < size; i++) {
        b[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
    }
}

// ---- The lists' fields ---------------------------------------------------------------------------------------------
using enum FieldType;

constexpr Field kMapFields[] = {
    {"start_position", f32, 0x60, 3},
    {"start_heading", f32, 0x6C},
    {"fog_color", u8, 0x50, 3},
    {"tint_color", u8, 0x78, 4},
    {"music", u8, 0x70, 1, false},
    {"item_light", u8, 0x71, 1, false},
    {"draw_distance", f32, 0x7C}, // rooms farther away than this are not drawn, 0: all are
};
constexpr Field kLightFields[] = {
    {"directions_x", f32, 0x00, 3}, // the three lights' x, then y, then z
    {"directions_y", f32, 0x10, 3},
    {"directions_z", f32, 0x20, 3},
    {"color_1", f32, 0x40, 3}, // 0 to 1
    {"color_2", f32, 0x50, 3},
    {"color_3", f32, 0x60, 3},
    {"ambient", f32, 0x70, 3},
};
constexpr Field kRoomFields[] = {
    {"position", f32, 0x00, 3, false},
    {"rotation", f32, 0x10, 3, false},
    {"scale", f32, 0x20, 3, false},
    {"model", u16, 0x30, 1, false},
    {"collision", u16, 0x32, 1, false},
    {"fog", u8, 0x34},
    {"light", u8, 0x35},
    {"link", u8, 0x3A, 1, false},
    {"flags", bits, 0x38, 1, false, 32, 32},
    {"box_low", f32, 0x60, 3, false},
    {"box_high", f32, 0x70, 3, false},
};
constexpr Field kObjectFields[] = {
    {"position", f32, 0x00, 3},
    {"rotation", f32, 0x10, 3},
    {"scale", f32, 0x20, 3},
    {"kind", u16, 0x30, 1, false}, // param/obj.prm's record
    {"model", u16, 0x32, 1, false},
    {"collision", u16, 0x34, 1, false},
    {"motion", u16, 0x36, 1, false},
    {"id", u8, 0x3A, 1, false}, // what the map's script knows it by, 0 none
    {"starts_off", bits, 0x38, 1, true, 49, 1},
    {"use_script", u16, 0x40},
    {"break_script", u16, 0x42},
    {"item_use_script", u16, 0x58},
    {"shown_from", u8, 0x5A, 1, false}, // the rooms it is drawn from (a flag block's bit), 0: those its own is
    {"params", s16, 0x44, 8}, // what they are depends on the kind
};
constexpr Field kEnemyFields[] = {
    {"position", f32, 0x00, 3},
    {"rotation", f32, 0x10, 3},
    {"scale", f32, 0x20, 3},
    {"kind", u16, 0x30}, // param/chr.prm's record: the creature's model is its own file, so a mod may change it
    {"mode", u8, 0x40, 1, false},
    {"variant", u8, 0x41, 1, false},
    {"id", u8, 0x3C, 1, false},
    {"start", bits, 0x38, 1, true, 59, 2}, // 2: not until the script starts it
    {"drops_item", bits, 0x38, 1, true, 62, 1},
    {"item", bits, 0x38, 1, true, 0, 16},
    {"deaths", u8, 0x3D}, // how often it can be killed, 0: it always comes back
    {"respawn_distance", u16, 0x50},
    {"respawn_chance", u8, 0x52},
    {"wake_distance", u16, 0x54},
    {"despawn_range", u16, 0x5A},
    {"wander_radius", u16, 0x4C},
    {"death_script", u16, 0x36},
    {"talk_script", u16, 0x4E},
    {"item_script", u16, 0x58},
};
constexpr Field kItemFields[] = {
    {"position", f32, 0x00, 3},
    {"rotation", f32, 0x10, 3},
    {"scale", f32, 0x20, 3},
    {"item", u16, 0x30},
    {"pickup_script", u16, 0x34},
    {"times", u8, 0x36}, // how often it can be picked up, 0: no limit
    {"chance", u8, 0x37},
    {"group", bits, 0x38, 1, true, 0, 4},
    {"id", u8, 0x3F, 1, false},
};

constexpr std::array<ListInfo, kListCount> kLists = {{
    {"map", kHeaderSize, 1, false, kMapFields},
    {"lights", 0x80, kLightCount, false, kLightFields},
    {"rooms", 0x80, 0x400, false, kRoomFields},
    {"objects", 0x80, 0x200 - kObjectsKept, true, kObjectFields}, // map_slot_objects
    {"enemies", 0x60, 128, true, kEnemyFields},  // entity_pool
    {"items", 0x40, 64, true, kItemFields},      // fixed_items
}};

struct Range {
    double low = 0.0, high = 0.0;
};

Range range_of(const Field &field) {
    switch (field.type) {
    case f32: return {-std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    case u8: return {0.0, 255.0};
    case s16: return {-32768.0, 32767.0};
    case u16: return {0.0, 65535.0};
    case bits: return {0.0, static_cast<double>((std::uint64_t{1} << field.width) - 1)};
    }
    return {};
}

std::size_t size_of(FieldType type) {
    switch (type) {
    case u8: return 1;
    case s16:
    case u16: return 2;
    case f32: return 4;
    case bits: return 8;
    }
    return 8;
}

} // namespace

const ListInfo &list_info(ListId list) { return kLists[static_cast<std::size_t>(list)]; }

std::optional<ListId> list_named(std::string_view name) {
    for (std::size_t i = 0; i < kLists.size(); i++) {
        if (kLists[i].name == name) {
            return static_cast<ListId>(i);
        }
    }
    return std::nullopt;
}

const Field *field_named(ListId list, std::string_view name) {
    for (const Field &field : list_info(list).fields) {
        if (field.name == name) {
            return &field;
        }
    }
    return nullptr;
}

double field_get(std::span<const std::uint8_t> record, const Field &field, std::size_t index) {
    const std::size_t at = field.offset + index * size_of(field.type);

    switch (field.type) {
    case u8: return record[at];
    case u16: return get16(record, at);
    case s16: return static_cast<std::int16_t>(get16(record, at));
    case bits: return static_cast<double>(get64(record, at) >> field.shift & ((std::uint64_t{1} << field.width) - 1));
    case f32: return get_float(record, at);
    }
    return 0.0;
}

bool field_set(std::span<std::uint8_t> record, const Field &field, std::size_t index, double value) {
    const std::size_t at = field.offset + index * size_of(field.type);
    const Range range = range_of(field);

    if (!std::isfinite(value) || value < range.low || value > range.high) {
        return false;
    }
    if (field.type == f32) {
        const float narrow = static_cast<float>(value);
        std::uint32_t word;
        std::memcpy(&word, &narrow, sizeof(word));
        put(record, at, word, 4);
        return true;
    }
    if (value != std::floor(value)) {
        return false;
    }
    const std::int64_t whole = static_cast<std::int64_t>(value);
    if (field.type == bits) {
        const std::uint64_t mask = ((std::uint64_t{1} << field.width) - 1) << field.shift;
        put(record, at, (get64(record, at) & ~mask) | static_cast<std::uint64_t>(whole) << field.shift, 8);
        return true;
    }
    put(record, at, static_cast<std::uint64_t>(whole), size_of(field.type));
    return true;
}

std::optional<MapFile> MapFile::read(std::span<const std::uint8_t> bytes, std::string *error) {
    const auto fail = [error](const char *what) {
        if (error != nullptr) {
            *error = what;
        }
        return std::nullopt;
    };
    if (bytes.size() < kRoomsAt) {
        return fail("too short for a map");
    }
    if (get32(bytes, 0) > bytes.size()) {
        return fail("cut short");
    }
    MapFile map;
    std::size_t at = kRoomsAt;
    const auto take = [&](ListId list, std::size_t from, std::size_t count) {
        const std::size_t size = count * list_info(list).record_size;
        if (count > list_info(list).room + (list == ListId::objects ? kObjectsKept : 0) || from + size > bytes.size()) {
            return false;
        }
        map.store(list).assign(bytes.begin() + static_cast<std::ptrdiff_t>(from),
                               bytes.begin() + static_cast<std::ptrdiff_t>(from + size));
        at = std::max(at, from + size);
        return true;
    };
    bool good = take(ListId::map, 0, 1) && take(ListId::lights, kLightsAt, kLightCount) &&
                take(ListId::rooms, kRoomsAt, get16(bytes, kRoomCountAt));
    at += get16(bytes, kFlagBlockCountAt) * kFlagBlockSize + kLinksSize;
    good = good && take(ListId::objects, at, get16(bytes, kObjectCountAt));
    good = good && take(ListId::enemies, at, get16(bytes, kEnemyCountAt));
    good = good && take(ListId::items, at, get16(bytes, kItemCountAt));
    at += kItemTablesSize;
    if (!good || at > bytes.size()) {
        return fail("its lists do not fit the file");
    }
    for (const std::size_t offset_at : kOffsetsAt) {
        const std::uint32_t offset = get32(bytes, offset_at);
        if (offset != 0 && (offset < at || offset > bytes.size() || offset % 16 != 0)) {
            return fail("a part of it is outside the file");
        }
    }
    if (get16(bytes, kObjectsBeforeAt) > get16(bytes, kObjectCountAt)) {
        return fail("its object counts disagree");
    }
    const std::uint32_t sound_bank = get32(bytes, kSoundBankOffsetAt);
    if (sound_bank == 0 || bytes.size() - sound_bank < 0x10) {
        return fail("it has no sound bank");
    }
    map.tables_end_ = at;
    map.original_.assign(bytes.begin(), bytes.end());
    return map;
}

std::vector<std::uint8_t> MapFile::write() const {
    const std::span<const std::uint8_t> before(original_);
    std::vector<std::uint8_t> out(before.begin(), before.begin() + kRoomsAt);
    const auto append = [&out](std::span<const std::uint8_t> bytes) {
        out.insert(out.end(), bytes.begin(), bytes.end());
    };

    std::copy(store(ListId::map).begin(), store(ListId::map).end(), out.begin());
    std::copy(store(ListId::lights).begin(), store(ListId::lights).end(), out.begin() + kLightsAt);
    append(store(ListId::rooms));
    append(before.subspan(out.size(), get16(before, kFlagBlockCountAt) * kFlagBlockSize + kLinksSize));
    append(store(ListId::objects));
    append(store(ListId::enemies));
    append(store(ListId::items));
    append(before.subspan(tables_end_ - kItemTablesSize)); // the item tables and all after them

    // the records' sizes are whole 16 bytes, so the rest keeps the alignment the game's DMA needs
    const std::size_t moved = out.size() - before.size();
    const std::uint32_t sound_bank = get32(before, kSoundBankOffsetAt);
    for (const std::size_t at : kOffsetsAt) {
        if (get32(before, at) != 0) {
            put(out, at, get32(before, at) + moved, 4);
        }
    }
    for (const std::size_t at : kSoundBankOffsets) {
        put(out, sound_bank + moved + at, get32(before, sound_bank + at) + moved, 4);
    }
    put(out, kObjectCountAt, count(ListId::objects), 2);
    put(out, kEnemyCountAt, count(ListId::enemies), 2);
    put(out, kItemCountAt, count(ListId::items), 2);
    if (count(ListId::objects) > original_count(ListId::objects)) {
        put(out, kObjectsBeforeAt, original_count(ListId::objects), 2);
    }
    return out;
}

std::size_t MapFile::count(ListId list) const { return store(list).size() / list_info(list).record_size; }

std::span<const std::uint8_t> MapFile::record(ListId list, std::size_t index) const {
    const std::size_t size = list_info(list).record_size;
    return std::span(store(list)).subspan(index * size, size);
}

std::span<std::uint8_t> MapFile::record(ListId list, std::size_t index) {
    const std::size_t size = list_info(list).record_size;
    return std::span(store(list)).subspan(index * size, size);
}

std::size_t MapFile::add_copy(ListId list, std::size_t of) {
    const std::span<const std::uint8_t> source = std::as_const(*this).record(list, of);
    const std::vector<std::uint8_t> copy(source.begin(), source.end());
    store(list).insert(store(list).end(), copy.begin(), copy.end());
    return count(list) - 1;
}

std::size_t MapFile::original_count(ListId list) const {
    switch (list) {
    case ListId::objects: {
        const std::size_t before = get16(original_, kObjectsBeforeAt);
        return before != 0 ? before : get16(original_, kObjectCountAt);
    }
    case ListId::enemies: return get16(original_, kEnemyCountAt);
    case ListId::items: return get16(original_, kItemCountAt);
    default: return count(list);
    }
}

std::vector<std::size_t> MapFile::model_work(Part part) const {
    constexpr std::size_t kPartWork = 0x80, kBones = 0x200;
    std::vector<std::size_t> work;
    std::size_t at = part_offset(part);
    for (std::size_t i = 0; i < part_count(part); i++) {
        const auto model = bytes_at(at, 0x10); // ModelFile, PosedModelFile
        if (!model) {
            break;
        }
        const bool bones = part == Part::jointed_models || get32(*model, 0x0C) != 0;
        work.push_back(get16(*model, 4) * kPartWork + (bones ? kBones : 0));
        at += get32(*model, 0);
        if (part != Part::room_models) { // an object's model has its texture after it
            const auto texture = bytes_at(at, 4);
            at += texture ? get32(*texture, 0) : 0;
        }
    }
    return work;
}

// As Map_ParseFile and Map_BuildModels share it out. Whether an object's model is a plain or a jointed one is its
// kind's (param/obj.prm), not the map's, so it counts the larger; and every object as one that moves.
std::size_t MapFile::work_bytes() const {
    constexpr std::size_t kInstance = 0x1C0, kMotions = 0x90, kVertex = 32, kWave = 8;
    const std::span<const std::uint8_t> bytes(original_);
    const std::size_t rooms = count(ListId::rooms), objects = count(ListId::objects);
    const auto work_of = [](const std::vector<std::size_t> &models, std::size_t model) {
        return model < models.size() ? models[model] : std::size_t{0};
    };
    std::size_t total = (rooms + objects + count(ListId::enemies) + get16(bytes, 0x3A)) * kInstance +
                        part_count(Part::room_models) * std::size_t{5} + 16;

    const std::vector<std::size_t> room_models = model_work(Part::room_models);
    for (std::size_t i = 0; i < rooms; i++) {
        const auto room = record(ListId::rooms, i);
        const std::size_t model = get16(room, 0x30);
        total += work_of(room_models, model);
        if ((get32(room, 0x3C) & 0x100) && model < room_models.size()) { // water: a wave for each vertex
            std::size_t at = part_offset(Part::room_models);
            auto size = bytes_at(at, 4); // (each model begins with its size)
            for (std::size_t k = 0; k < model && size; k++) {
                at += get32(*size, 0);
                size = bytes_at(at, 4);
            }
            total += (size ? get32(*size, 0) : 0) / kVertex * kWave + 16;
        }
    }
    const std::vector<std::size_t> plain = model_work(Part::plain_models), jointed = model_work(Part::jointed_models);
    for (std::size_t i = 0; i < objects; i++) {
        const std::size_t model = get16(record(ListId::objects, i), 0x32);
        total += std::max(work_of(plain, model), work_of(jointed, model)) + kMotions;
    }
    return total;
}

std::uint32_t MapFile::part_offset(Part part) const {
    constexpr std::array<std::size_t, 8> at = {0x04, 0x08, 0x0C, 0x10, 0x14, 0x18, 0x20, 0x24};
    return get32(original_, at[static_cast<std::size_t>(part)]);
}

std::uint16_t MapFile::part_count(Part part) const {
    switch (part) {
    case Part::room_models: return get16(original_, 0x2C);
    case Part::plain_models: return get16(original_, 0x30);
    case Part::jointed_models: return get16(original_, 0x32);
    case Part::object_collision: return get16(original_, 0x34);
    case Part::object_motions: return get16(original_, 0x36);
    default: return 0;
    }
}

std::optional<std::span<const std::uint8_t>> MapFile::bytes_at(std::size_t offset, std::size_t size) const {
    if (offset > original_.size() || size > original_.size() - offset) {
        return std::nullopt;
    }
    return std::span(original_).subspan(offset, size);
}

} // namespace port::map
