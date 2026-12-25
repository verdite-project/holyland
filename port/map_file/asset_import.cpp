#include "asset_import.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <set>
#include <string_view>
#include <vector>

#include "little_endian.hpp"

namespace port::map {
namespace {

constexpr std::uint16_t kNone = 0xFFFF;

// ---- param/obj.prm: a map object's kind (decomp: MapObjectUnk04) ---------------------------------------------------
constexpr std::size_t kKindSize = 0x80;
constexpr std::uint32_t kKindJointed = 0x100, kKindMoves = 0x200;

struct Kind {
    std::uint32_t flags = 0;
    bool has_model = false, has_collision = false;
};

std::optional<Kind> kind_of(Bytes kinds, std::size_t number) {
    const std::size_t at = number * kKindSize;
    if (at + kKindSize > kinds.size()) {
        return std::nullopt;
    }
    return Kind{get32(kinds, at), get16(kinds, at + 4) != kNone, get16(kinds, at + 6) != kNone};
}

// ---- Whether a model has all the textures it is drawn with ---------------------------------------------------------
// A few of the disc's use some that their map uploads too; those cannot be taken out of it.
struct Range {
    std::uint32_t low = 0, high = 0; // in the GS's blocks
};

std::uint32_t bits_of_pixel(std::uint32_t format) {
    constexpr std::pair<std::uint32_t, std::uint32_t> kBits[] = {{0, 32}, {1, 24}, {2, 16}, {10, 16}, {19, 8},
                                                                 {20, 4}, {27, 8}, {36, 4}, {44, 4}};
    const auto *found = std::find_if(std::begin(kBits), std::end(kBits), [&](const auto &b) { return b.first == format; });
    return found != std::end(kBits) ? found->second : 0;
}

// Where a GIF packet uploads to
void uploads_of(Bytes gif, std::vector<Range> &out) {
    constexpr std::uint64_t kBitBltBuf = 0x50, kTrxReg = 0x52;
    std::uint64_t target = 0, size = 0;
    for (std::size_t at = 0; at + 16 <= gif.size();) {
        const std::uint64_t tag = get64(gif, at);
        const std::size_t loops = tag & 0x7FFF, form = tag >> 58 & 3, registers = (tag >> 60) != 0 ? tag >> 60 : 16;
        at += 16;
        if (form == 0) { // registers with their addresses
            for (std::size_t i = 0; i < loops * registers && at + 16 <= gif.size(); i++, at += 16) {
                const std::uint64_t address = get64(gif, at + 8);
                target = address == kBitBltBuf ? get64(gif, at) : target;
                size = address == kTrxReg ? get64(gif, at) : size;
            }
        } else if (form == 2) { // pixels
            const std::uint32_t low = target >> 32 & 0x3FFF;
            const std::uint64_t pixels = (size & 0xFFF) * (size >> 32 & 0xFFF);
            const std::uint64_t bits = pixels * bits_of_pixel(target >> 56 & 0x3F);
            constexpr std::uint32_t kBlockBits = 2048;
            out.push_back({low, low + std::max<std::uint32_t>(1, static_cast<std::uint32_t>(bits / kBlockBits))});
            at += loops * 16;
        } else {
            return;
        }
    }
}

std::vector<Range> uploads_of_table(Bytes table) {
    std::vector<Range> out;
    for (std::size_t i = 0; table.size() >= 8 && i < get32(table, 4) && 16 * (i + 2) <= table.size(); i++) {
        const std::size_t at = get32(table, 16 * (i + 1));
        constexpr std::size_t kHead = 32; // its size, then the DMA's and VIF's words
        if (at + kHead > table.size()) {
            break;
        }
        const std::size_t end = std::min(table.size(), at + 16 + std::size_t{get16(table, at)} * 16);
        uploads_of(table.subspan(at + kHead, end - std::min(end, at + kHead)), out);
    }
    return out;
}

// Each block of vertices names a texture and, for pictures with a palette, its colours
bool brings_its_textures(const TexturedModel &textured, bool jointed) {
    const Bytes model = textured.model;
    const std::vector<Range> uploads = uploads_of_table(textured.textures);
    const auto brought = [&](std::uint32_t block) {
        return std::any_of(uploads.begin(), uploads.end(), [&](const Range &r) { return block >= r.low && block < r.high; });
    };
    const std::size_t parts_at = jointed ? 0x210 : 0x10, part_size = jointed ? 0x10 : 0x30, offset_at = jointed ? 0 : 0x24,
                      tex0_at = jointed ? 0x30 : 0x40;
    for (std::size_t part = 0; model.size() >= 6 && part < get16(model, 4); part++) {
        const std::size_t head = parts_at + part * part_size + offset_at;
        if (head + 6 > model.size()) {
            return false;
        }
        std::size_t at = get32(model, head);
        for (std::size_t block = 0; block < get16(model, head + 4); block++) {
            if (at + tex0_at + 8 > model.size()) {
                return false;
            }
            const std::uint64_t tex0 = get64(model, at + tex0_at);
            const std::uint32_t format = tex0 >> 20 & 0x3F;
            const bool palette = bits_of_pixel(format) == 8 || bits_of_pixel(format) == 4;
            if (tex0 != 0 && (!brought(tex0 & 0x3FFF) || (palette && !brought(tex0 >> 37 & 0x3FFF)))) {
                return false;
            }
            at += (std::size_t{get16(model, at)} + 1) * 16;
        }
    }
    return true;
}

// ---- Parts of one map put into another --------------------------------------------------------------------------------
bool same(const Blob &a, const Blob &b) { return a == b; }
bool same(const TexturedModel &a, const TexturedModel &b) { return a.model == b.model && a.textures == b.textures; }

// Its number in `to`, where it goes unless it is there already
template <typename Part> std::uint16_t number_in(std::vector<Part> &to, const Part &part) {
    const auto found = std::find_if(to.begin(), to.end(), [&](const Part &there) { return same(there, part); });
    const auto number = static_cast<std::uint16_t>(found - to.begin());
    if (found == to.end()) {
        to.push_back(part);
    }
    return number;
}

const Field &field(ListId list, std::string_view name) { return *field_named(list, name); }
std::size_t whole_field(Bytes record, ListId list, std::string_view name) {
    return static_cast<std::size_t>(field_get(record, field(list, name)));
}

std::string place(ListId list, int number, std::size_t index) {
    return "map " + std::to_string(number) + "'s " + name_of(list, index);
}

// The game's loader loses its place after a model no object uses, so only what the object's kind uses goes in
Problem import_object_parts(Bytes kinds, const MapContents &from, MapContents &to, Blob &record) {
    const auto kind = kind_of(kinds, whole_field(record, ListId::objects, "kind"));
    const std::size_t model = whole_field(record, ListId::objects, "model"),
                      collision = whole_field(record, ListId::objects, "collision"),
                      motion = whole_field(record, ListId::objects, "motion");
    if (!kind) {
        return "is of no kind the disc knows";
    }
    if (kind->has_model) {
        const bool jointed = (kind->flags & kKindJointed) != 0;
        const std::vector<TexturedModel> &models = jointed ? from.jointed_models : from.plain_models;
        if (model >= models.size()) {
            return "has no model";
        }
        if (!brings_its_textures(models[model], jointed)) {
            return "uses its map's textures, so it cannot be in another";
        }
        field_set(record, field(ListId::objects, "model"), 0, number_in(jointed ? to.jointed_models : to.plain_models, models[model]));
    }
    if (kind->has_collision && collision < from.object_collision.size()) {
        field_set(record, field(ListId::objects, "collision"), 0, number_in(to.object_collision, from.object_collision[collision]));
    }
    if (kind->has_model && (kind->flags & kKindMoves) != 0 && motion < from.motions.size()) {
        field_set(record, field(ListId::objects, "motion"), 0, number_in(to.motions, from.motions[motion]));
    }
    return "";
}

void clear_ties(std::span<std::uint8_t> record, ListId list) {
    for (const Field &each : list_info(list).fields) {
        const bool tie = each.name.ends_with("_script") || each.name == "id" || each.name == "shown_from" || each.name == "starts_off";
        if (tie) {
            field_set(record, each, 0, 0);
        }
    }
    constexpr int kByScript = 2; // an enemy's "start": not until its map's script starts it
    if (list == ListId::enemies && whole_field(record, list, "start") == kByScript) {
        field_set(record, field(list, "start"), 0, 0);
    }
    if (list == ListId::enemies) {
        use_any_place(record);
    }
}

// ---- The models items lie on the ground with: a table of which they are (MapItem_FindModelSource) -------------------
constexpr std::size_t kItemKinds = 32;

std::optional<std::size_t> item_kind_place(Bytes tables, std::uint16_t kind) {
    for (std::size_t i = 0; i < kItemKinds; i++) {
        if (get16(tables, i * 2) == kind) {
            return i;
        }
    }
    return std::nullopt;
}

} // namespace

void use_any_place(std::span<std::uint8_t> enemy) {
    constexpr std::size_t kPlaceAt = 0x34; // (decomp: EntitySpawnInfo.pool_size)
    constexpr std::uint8_t kAny = 0xFF;    // (5 or more: Entity_StartLoadsInRange)
    enemy[kPlaceAt] = kAny;
}

DiscFiles::DiscFiles(MapReadDisc read)
    : read_([read](const std::string &name) {
          std::uint32_t size = 0;
          const std::unique_ptr<unsigned char, decltype(&std::free)> bytes(read(name.c_str(), &size), &std::free);
          return bytes ? Blob(bytes.get(), bytes.get() + size) : Blob();
      }) {}

const Blob &DiscFiles::file(const std::string &name) {
    const auto found = files_.find(name);
    return found != files_.end() ? found->second : files_.emplace(name, read_(name)).first->second;
}

const MapContents *DiscFiles::map(int number) {
    auto found = maps_.find(number);
    if (found == maps_.end()) {
        std::array<char, 24> name{};
        std::snprintf(name.data(), name.size(), "%03d.map", number);
        found = maps_.emplace(number, MapContents::read(read_(name.data()), nullptr)).first;
    }
    return found->second ? &*found->second : nullptr;
}

Problem import_record(DiscFiles &disc, MapContents &to, ListId list, int number, std::size_t index) {
    const MapContents *from = disc.map(number);
    if (from == nullptr) {
        return "the disc has no map " + std::to_string(number);
    }
    const Blob &records = list == ListId::objects ? from->objects : list == ListId::enemies ? from->enemies : from->items;
    Blob &into = list == ListId::objects ? to.objects : list == ListId::enemies ? to.enemies : to.items;
    const std::size_t size = list_info(list).record_size;
    if (index >= records.size() / size) {
        return "the disc has no " + place(list, number, index);
    }
    if (into.size() / size >= list_info(list).room) {
        return "more than the game's " + std::to_string(list_info(list).room) + " " + std::string(list_info(list).name);
    }
    const auto start = records.begin() + static_cast<std::ptrdiff_t>(index * size);
    Blob record(start, start + static_cast<std::ptrdiff_t>(size));
    if (list == ListId::objects) {
        if (const Problem problem = import_object_parts(disc.file("param/obj.prm"), *from, to, record); !problem.empty()) {
            return place(list, number, index) + " " + problem;
        }
    }
    clear_ties(record, list);
    into.insert(into.end(), record.begin(), record.end());
    return "";
}

// What the map's objects of the types that put out an item hold: their first parameter, 0 for nothing (decomp:
// MapItem_PutOutForObject)
static std::set<int> held_items(const MapFile &map, Bytes kinds) {
    constexpr std::uint8_t kHolder = 3, kChest = 4, kContainer = 21; // (a kind's first byte)
    const Field &kind = *field_named(ListId::objects, "kind"), &params = *field_named(ListId::objects, "params");
    std::set<int> out;
    for (std::size_t i = 0; i < map.count(ListId::objects); i++) {
        const auto object = map.record(ListId::objects, i);
        const std::size_t at = static_cast<std::size_t>(field_get(object, kind)) * kKindSize;
        const int item = static_cast<int>(field_get(object, params, 0));
        if (item > 0 && at < kinds.size() && (kinds[at] == kHolder || kinds[at] == kChest || kinds[at] == kContainer)) {
            out.insert(item);
        }
    }
    return out;
}

std::set<int> lying_items(const MapFile &map, DiscFiles &disc) {
    constexpr int kNoItem = 0xFFFF;
    std::set<int> out = held_items(map, disc.file("param/obj.prm"));
    for (std::size_t i = 0; i < map.count(ListId::items); i++) {
        out.insert(static_cast<int>(field_get(map.record(ListId::items, i), *field_named(ListId::items, "item"))));
    }
    for (std::size_t i = 0; i < map.count(ListId::enemies); i++) {
        const auto enemy = map.record(ListId::enemies, i);
        if (field_get(enemy, *field_named(ListId::enemies, "drops_item")) != 0) {
            out.insert(static_cast<int>(field_get(enemy, *field_named(ListId::enemies, "item"))));
        }
    }
    out.erase(kNoItem);
    return out;
}

std::string item_model_file(int kind) {
    std::array<char, 32> name{};
    std::snprintf(name.data(), name.size(), "item/i%04d.lying", kind);
    return name.data();
}

std::optional<TexturedModel> item_model(DiscFiles &disc, std::uint16_t kind) {
    const Blob &own = disc.file(item_model_file(kind));
    if (own.size() > 4 && get32(own, 0) < own.size()) {
        const auto middle = own.begin() + static_cast<std::ptrdiff_t>(get32(own, 0));
        return TexturedModel{{own.begin(), middle}, {middle, own.end()}};
    }
    constexpr int kMaps = 128;
    for (int number = 0; number < kMaps; number++) {
        const MapContents *from = disc.map(number);
        const auto there = from != nullptr ? item_kind_place(from->item_tables, kind) : std::nullopt;
        if (there && *there < from->item_models.size() && brings_its_textures(from->item_models[*there], false)) {
            return from->item_models[*there];
        }
    }
    return std::nullopt;
}

Problem import_item_model(DiscFiles &disc, MapContents &to, int item) {
    constexpr std::size_t kItemSize = 0x40, kModelAt = 0x30; // param/item_nam.prm (decomp: ItemNameDef)
    const Blob &items = disc.file("param/item_nam.prm");
    const std::size_t at = static_cast<std::size_t>(std::max(item, 0)) * kItemSize;
    if (item < 0 || at + kItemSize > items.size()) {
        return "there is no item " + std::to_string(item);
    }
    const std::uint16_t kind = get16(items, at + kModelAt);
    if (item_kind_place(to.item_tables, kind)) {
        return "";
    }
    const auto free = item_kind_place(to.item_tables, kNone);
    if (!free || *free != to.item_models.size()) { // (the table and the models go together)
        return "more than " + std::to_string(kItemKinds) + " kinds of item in one map";
    }
    std::optional<TexturedModel> model = item_model(disc, kind);
    if (!model) {
        return "item " + std::to_string(item) + " lies in no map of the disc, so there is no model of it to show";
    }
    put16(to.item_tables, *free * 2, kind);
    to.item_models.push_back(std::move(*model));
    return "";
}

} // namespace port::map
