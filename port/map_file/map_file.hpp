// A map of the game (KF4.DAT's NNN.map) taken apart and put together again: its lists of rooms, objects, enemies and
// items, its lights and its header's settings. For the map editor's export (map_export.hpp) and the mods' map changes
// (map_changes.h).
//
// Every list is fixed-size records, kept as the file has them; what a record's bytes mean is the list's table of
// fields (decomp: map/map.h, model/model.h, entity/entity.h), so a newly understood field is one more row there.
// What is not a list (models, textures, collision, sounds, the script) is kept whole and only moved.
//
// No disc, no game state, no globals. Any thread.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace port::map {

enum class ListId { map, lights, rooms, objects, enemies, items };
inline constexpr std::size_t kListCount = 6;

enum class FieldType { f32, u8, s16, u16, bits }; // bits: some bits of a little-endian 64-bit word

struct Field {
    std::string_view name;
    FieldType type = FieldType::u8;
    std::uint16_t offset = 0;
    std::uint8_t count = 1;      // how many of them, one after the other (a position: 3)
    bool editable = true;        // a mod's changes may set it
    std::uint8_t shift = 0;      // bits: the lowest bit
    std::uint8_t width = 0;      // bits: how many
};

struct ListInfo {
    std::string_view name; // as in map.json and the changes ("objects")
    std::size_t record_size = 0;
    std::size_t room = 0;  // the most the game has room for
    bool grows = false;    // records may be added and removed
    std::span<const Field> fields;
};

const ListInfo &list_info(ListId list);
std::optional<ListId> list_named(std::string_view name);
const Field *field_named(ListId list, std::string_view name);

// The index'th value of a record's field, and the same set. Setting fails (the record is left alone) for a value the
// field cannot hold: out of range, not whole for a whole-number field, or not finite.
double field_get(std::span<const std::uint8_t> record, const Field &field, std::size_t index = 0);
bool field_set(std::span<std::uint8_t> record, const Field &field, std::size_t index, double value);

class MapFile {
public:
    // The map in `bytes`; nullopt with *error said when it is not one, is cut short or its parts overlap
    static std::optional<MapFile> read(std::span<const std::uint8_t> bytes, std::string *error);
    // The file again: byte for byte what was read when nothing was changed
    std::vector<std::uint8_t> write() const;

    std::size_t count(ListId list) const;
    std::span<const std::uint8_t> record(ListId list, std::size_t index) const; // index below count()
    std::span<std::uint8_t> record(ListId list, std::size_t index);
    // A copy of a record at the list's end (the others keep their numbers: saves know them by these); its index.
    // Only for a list that grows.
    std::size_t add_copy(ListId list, std::size_t of);
    // How many the file had when read (or before an earlier change, when it had been written with additions)
    std::size_t original_count(ListId list) const;

    // The working memory the game needs for the map, in the PS2's bytes, at most: it has kWorkRoom for each map
    std::size_t work_bytes() const;
    static constexpr std::size_t kWorkRoom = 0x100000;
    // The game holds two maps at once in kFilesRoom bytes, each rounded up to kFileStep, and stops for good when they do
    // not fit. The disc's largest takes kLargestFile, so a file up to kFileRoom fits beside any.
    static constexpr std::size_t kFilesRoom = 0xA80000, kFileStep = 0x40000, kLargestFile = 0x600000;
    static constexpr std::size_t kFileRoom = kFilesRoom - kLargestFile;

    // The rest of the file, by the offsets its header gives (those of the file as read). nullopt: past the end.
    enum class Part { room_models, room_collision, plain_models, jointed_models, object_collision, object_motions,
                      item_models, textures };
    std::uint32_t part_offset(Part part) const;
    std::uint16_t part_count(Part part) const; // how many models or meshes (textures and item models: 0)
    std::optional<std::span<const std::uint8_t>> bytes_at(std::size_t offset, std::size_t size) const;

private:
    MapFile() = default;
    std::vector<std::size_t> model_work(Part part) const; // each model's working memory
    std::vector<std::uint8_t> &store(ListId list) { return lists_[static_cast<std::size_t>(list)]; }
    const std::vector<std::uint8_t> &store(ListId list) const { return lists_[static_cast<std::size_t>(list)]; }

    std::vector<std::uint8_t> original_;                        // the file as read
    std::array<std::vector<std::uint8_t>, kListCount> lists_;   // each list's records, back to back
    std::size_t tables_end_ = 0;                                // where the lists end and the rest begins in original_
};

} // namespace port::map
