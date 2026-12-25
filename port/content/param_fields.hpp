// The fields content.json may give an item, a creature or a magic (port/content.h): what each is called there and where it lies
// in the game's parameter files. A new field is a new row. No state: any thread.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "cJSON.h"

namespace port::content {

// The game's parameter files, as the archive has them: the item tables, a record per item; the creatures', a record per
// kind of creature; the magic's, a row per magic; and the effects', a record each
enum class ParamTable { name, carried, weapon, worn, creature, magic, effect };

struct TableInfo {
    const char *member;
    std::size_t record_size;
    int first_item; // whose record is the table's first (the creatures': kind 0)
    int disc_rows;
};
const TableInfo &table_info(ParamTable table);

// The one of `carried`, `weapon` and `worn` that the game's item `item` (0 to 379) has a record in
ParamTable table_of(int disc_item);

struct ParamField {
    const char *name;
    ParamTable table;
    std::size_t offset;
    enum class Is { byte, number, signed_number, real, bits, item, magic, effect } is;
    int count = 1;           // numbers in a list, one after the other
    double scale = 1;        // the game's number is this times the file's
    double least = 0, most = 65535;
    unsigned shift = 0, width = 8; // Is::bits: of the byte at offset
};
std::span<const ParamField> item_fields();
// A creature's, in ParamTable::creature (content.json's "creatures" and "creature_changes")
std::span<const ParamField> creature_fields();
// A magic's, in ParamTable::magic (content.json's "magic" and "magic_changes")
std::span<const ParamField> magic_fields();
// An effect's, in ParamTable::effect (content.json's "effects" and "effect_changes")
std::span<const ParamField> effect_fields();

// A creature's attacks (content.json's "melee" and "ranged"): a list of up to `count` records lying one after the other
// from `first` in its record, each an object of `fields` (their offsets from the record's start), and with a list of up
// to three `parts` ("hits", "shots") lying from `parts_first` in it. A record or part left out, or null, is the like's.
struct AttackRecords {
    const char *name;
    std::size_t first, size;
    int count;
    std::span<const ParamField> fields;
    const char *parts;
    std::size_t parts_first, part_size;
    std::span<const ParamField> part_fields;
};
std::span<const AttackRecords> creature_attacks();

// Finds what a file names: -1 when there is no such thing
struct Names {
    virtual int number(std::string_view item) const = 0;
    virtual int magic(std::string_view name) const = 0; // its row of param/magic.prm
    virtual int effect(std::string_view name) const = 0; // its record of param/sfx.prm

protected:
    ~Names() = default;
};

// A name content.json gives a thing of its mod's own: small letters, digits and _, not all digits (a number is the game's)
bool good_name(std::string_view name);
// A behaviour's script: a .gd file's path in the mod's folder, neither out of it nor absolute
bool script_path(std::string_view path);

// Puts `value` into an item's record of the field's table; "" when done, else what is wrong with it
std::string set_field(const ParamField &field, const cJSON *value, const Names &names, std::span<std::uint8_t> record);

} // namespace port::content
