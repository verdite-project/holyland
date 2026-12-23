#include "param_fields.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace port::content {
namespace {

using Is = ParamField::Is;

constexpr TableInfo kTables[] = {
    {"param/item_nam.prm", 0x40, 0, 380},
    {"param/item_cmn.prm", 0x20, 0, 150},
    {"param/item_wpn.prm", 0x90, 150, 70},
    {"param/item_pct.prm", 0x40, 220, 160},
    {"param/chr.prm", 0x450, 0, 256}, // (after the records, data they point into: creatures.cpp)
    {"param/magic.prm", 0x110, 0, 256},
    {"param/sfx.prm", 0x120, 0, 1024},
};

// (decomp: GameDefinition, LevelDef, ItemCommonDef, PlayerItemDef, LevelRecordDef)
constexpr ParamField kFields[] = {
    // every item
    {.name = "weight", .table = ParamTable::name, .offset = 0x33, .is = Is::byte, .scale = 10, .most = 255}, // kilograms
    {.name = "upgrade_minutes", .table = ParamTable::name, .offset = 0x36, .is = Is::byte, .most = 255},
    {.name = "experience_per_level", .table = ParamTable::name, .offset = 0x37, .is = Is::byte, .most = 255},
    {.name = "starting_level", .table = ParamTable::name, .offset = 0x3C, .is = Is::byte, .least = 1, .most = 100}, // percent
    // what is carried
    {.name = "use", .table = ParamTable::carried, .offset = 0x00, .is = Is::byte, .most = 8}, // ItemCommonDef.type
    {.name = "after_use", .table = ParamTable::carried, .offset = 0x01, .is = Is::bits, .most = 2, .shift = 4, .width = 4}, // 0 gone, 1 kept, 2 turns_into
    {.name = "turns_into", .table = ParamTable::carried, .offset = 0x02, .is = Is::item},
    {.name = "hp_heal", .table = ParamTable::carried, .offset = 0x04, .is = Is::number},
    {.name = "mp_heal", .table = ParamTable::carried, .offset = 0x06, .is = Is::number},
    {.name = "cures", .table = ParamTable::carried, .offset = 0x08, .is = Is::number, .most = 63}, // a bit per ailment
    {.name = "not_usable", .table = ParamTable::carried, .offset = 0x0E, .is = Is::bits, .most = 1, .shift = 0, .width = 1},
    {.name = "only_one", .table = ParamTable::carried, .offset = 0x0E, .is = Is::bits, .most = 1, .shift = 1, .width = 1},
    // a weapon: slash, strike, stab, fire, earth, wind, water, light, dark
    {.name = "attack", .table = ParamTable::weapon, .offset = 0x00, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "attack_level_2", .table = ParamTable::weapon, .offset = 0x12, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "attack_level_3", .table = ParamTable::weapon, .offset = 0x24, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "ailments", .table = ParamTable::weapon, .offset = 0x36, .is = Is::number, .count = 6, .most = 100},
    {.name = "magic", .table = ParamTable::weapon, .offset = 0x42, .is = Is::magic}, // cast by the use button, a blow, then the magic button while it swings
    {.name = "magic_frame", .table = ParamTable::weapon, .offset = 0x44, .is = Is::number},
    {.name = "magic_power", .table = ParamTable::weapon, .offset = 0x8A, .is = Is::number},
    {.name = "magic_magic", .table = ParamTable::weapon, .offset = 0x8C, .is = Is::number},
    {.name = "second_magic", .table = ParamTable::weapon, .offset = 0x52, .is = Is::magic}, // a bow's: what it shoots
    {.name = "second_magic_frame", .table = ParamTable::weapon, .offset = 0x54, .is = Is::number},
    {.name = "ammunition", .table = ParamTable::weapon, .offset = 0x62, .is = Is::byte, .most = 149}, // one of the game's items
    {.name = "handling", .table = ParamTable::weapon, .offset = 0x63, .is = Is::byte, .most = 2}, // one hand, two, a bow
    {.name = "weapon_bonuses", .table = ParamTable::weapon, .offset = 0x64, .is = Is::byte, .count = 2, .most = 11},
    {.name = "weapon_bonus_amounts", .table = ParamTable::weapon, .offset = 0x66, .is = Is::byte, .count = 2, .most = 255},
    {.name = "length", .table = ParamTable::weapon, .offset = 0x68, .is = Is::number}, // centimetres, as the shops show it
    {.name = "arc_up_down", .table = ParamTable::weapon, .offset = 0x6C, .is = Is::real, .most = 360}, // degrees
    {.name = "arc_sideways", .table = ParamTable::weapon, .offset = 0x70, .is = Is::real, .most = 360},
    {.name = "reach", .table = ParamTable::weapon, .offset = 0x74, .is = Is::real, .most = 10000}, // centimetres, and 100 more
    {.name = "damage_to_objects", .table = ParamTable::weapon, .offset = 0x7F, .is = Is::byte, .most = 255},
    {.name = "double_hit", .table = ParamTable::weapon, .offset = 0x86, .is = Is::byte, .most = 100}, // percent
    // what is worn
    {.name = "defence", .table = ParamTable::worn, .offset = 0x00, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "ailment_defence", .table = ParamTable::worn, .offset = 0x12, .is = Is::number, .count = 6, .most = 100},
    {.name = "bonuses", .table = ParamTable::worn, .offset = 0x1F, .is = Is::byte, .count = 2, .most = 11},
    {.name = "bonus_amounts", .table = ParamTable::worn, .offset = 0x21, .is = Is::byte, .count = 2, .most = 255},
};

// (decomp: EntityParams, entity/entity.h)
constexpr ParamField kCreatureFields[] = {
    {.name = "hit_points", .table = ParamTable::creature, .offset = 0x0A, .is = Is::number, .least = 1},
    {.name = "experience", .table = ParamTable::creature, .offset = 0x0E, .is = Is::number},
    {.name = "gold", .table = ParamTable::creature, .offset = 0x230, .is = Is::number}, // half for sure, the rest by chance
    {.name = "drop", .table = ParamTable::creature, .offset = 0x232, .is = Is::item},
    {.name = "drop_chance", .table = ParamTable::creature, .offset = 0x236, .is = Is::byte, .most = 100}, // percent
    {.name = "second_drop", .table = ParamTable::creature, .offset = 0x234, .is = Is::item}, // when the first's roll fails
    {.name = "second_drop_chance", .table = ParamTable::creature, .offset = 0x237, .is = Is::byte, .most = 100},
    // slash, strike, stab, fire, earth, wind, water, light, dark: 100 and up, immune
    {.name = "resistances", .table = ParamTable::creature, .offset = 0xD4, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "physical_defence", .table = ParamTable::creature, .offset = 0xE6, .is = Is::number, .most = 999},
    {.name = "magic_defence", .table = ParamTable::creature, .offset = 0xE8, .is = Is::number, .most = 999},
    {.name = "ailment_defence", .table = ParamTable::creature, .offset = 0xEA, .is = Is::byte, .count = 4, .most = 100}, // percent
    {.name = "critical_defence", .table = ParamTable::creature, .offset = 0xC9, .is = Is::byte, .most = 100},
    {.name = "dodge_chance", .table = ParamTable::creature, .offset = 0xCA, .is = Is::byte, .most = 255}, // out of 500
    {.name = "guard_chance", .table = ParamTable::creature, .offset = 0xCB, .is = Is::byte, .most = 255},
    {.name = "attack_delay", .table = ParamTable::creature, .offset = 0xC8, .is = Is::byte, .most = 255}, // frames
    {.name = "speed", .table = ParamTable::creature, .offset = 0x54, .is = Is::real, .most = 1000},
    {.name = "turn_speed", .table = ParamTable::creature, .offset = 0x5C, .is = Is::real, .most = 1000},
    {.name = "size", .table = ParamTable::creature, .offset = 0xD2, .is = Is::byte, .least = 10, .most = 255}, // percent
};

// (decomp: EntityParamsUnk240, entity/entity.h) a melee attack: the kind's own AI draws it by weight when the player is in
// its reach; a creature whose script thinks (game/verdot_creature.h) does it when told. Its motion is action 20 + n.
constexpr ParamField kMeleeFields[] = {
    {.name = "weight", .table = ParamTable::creature, .offset = 0x00, .is = Is::byte, .most = 255}, // 0: never drawn
    {.name = "turn_until", .table = ParamTable::creature, .offset = 0x01, .is = Is::byte, .most = 255}, // frame: turns to the player before it
    {.name = "delay", .table = ParamTable::creature, .offset = 0x02, .is = Is::byte, .most = 255}, // frames before the next attack
    {.name = "hit_until", .table = ParamTable::creature, .offset = 0x03, .is = Is::byte, .most = 255}, // frame the hit window ends on
    {.name = "reach", .table = ParamTable::creature, .offset = 0x04, .is = Is::number, .count = 2}, // nearest (0: none), farthest
    {.name = "widest_angle", .table = ParamTable::creature, .offset = 0x08, .is = Is::real, .most = 3.15}, // radians off its heading
    {.name = "armour_worn", .table = ParamTable::creature, .offset = 0x0C, .is = Is::byte, .most = 255}, // the player's piece it wears
    {.name = "heading_offset", .table = ParamTable::creature, .offset = 0x0E, .is = Is::signed_number, .least = -180, .most = 180}, // degrees
};
// (EntityParamsUnk240Part) one of its three hits: the player in its arc and reach during its frames is hit
constexpr ParamField kMeleeHitFields[] = {
    // slash, strike, stab, fire, earth, wind, water, light, dark: as a weapon's "attack"
    {.name = "attack", .table = ParamTable::creature, .offset = 0x00, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "ailments", .table = ParamTable::creature, .offset = 0x12, .is = Is::number, .count = 4, .most = 100}, // percent, less the player's defence
    {.name = "knockback", .table = ParamTable::creature, .offset = 0x1E, .is = Is::bits, .most = 1, .shift = 0, .width = 1},
    {.name = "mp_damage", .table = ParamTable::creature, .offset = 0x1F, .is = Is::byte, .most = 255}, // (Creatures: turns on bit 1 of 0x1E)
    {.name = "reach", .table = ParamTable::creature, .offset = 0x20, .is = Is::number, .most = 9999}, // beyond its own radius
    {.name = "half_arc", .table = ParamTable::creature, .offset = 0x22, .is = Is::number, .most = 180}, // degrees
    {.name = "frames", .table = ParamTable::creature, .offset = 0x24, .is = Is::number, .count = 2}, // first (0: no hit), last
};
// (EntityParamsUnk3D8Array) a ranged attack: its motion is action 23 + n
constexpr ParamField kRangedFields[] = {
    {.name = "weight", .table = ParamTable::creature, .offset = 0x00, .is = Is::byte, .most = 255},
    {.name = "turn_until", .table = ParamTable::creature, .offset = 0x01, .is = Is::byte, .most = 255},
    {.name = "delay", .table = ParamTable::creature, .offset = 0x02, .is = Is::byte, .most = 255},
    {.name = "reach", .table = ParamTable::creature, .offset = 0x04, .is = Is::number, .count = 2},
    {.name = "widest_angle", .table = ParamTable::creature, .offset = 0x08, .is = Is::real, .most = 3.15},
    {.name = "heading_offset", .table = ParamTable::creature, .offset = 0x0E, .is = Is::signed_number, .least = -180, .most = 180},
};
// (EntityParamsUnk3D8Launch) one of its three shots, launched on its frame from a point of the model
constexpr ParamField kShotFields[] = {
    {.name = "effect", .table = ParamTable::creature, .offset = 0x00, .is = Is::byte, .most = 255}, // param/sfx.prm's, as a magic's
    {.name = "point", .table = ParamTable::creature, .offset = 0x01, .is = Is::byte, .most = 255}, // 255: from its middle, ahead
    {.name = "frame", .table = ParamTable::creature, .offset = 0x02, .is = Is::number}, // 0: no shot
};
constexpr AttackRecords kAttacks[] = {
    {.name = "melee", .first = 0x240, .size = 0x88, .count = 3, .fields = kMeleeFields, .parts = "hits", .parts_first = 0x10,
     .part_size = 0x28, .part_fields = kMeleeHitFields},
    {.name = "ranged", .first = 0x3D8, .size = 0x1C, .count = 3, .fields = kRangedFields, .parts = "shots", .parts_first = 0x10,
     .part_size = 0x04, .part_fields = kShotFields},
};

// (decomp: FxTableEntry, effect/effect.h) what the first of a magic's three hit checks does, then what casting it does
// to the player
constexpr std::size_t kHit = 0x34, kStats = 0xAC;
constexpr ParamField kMagicFields[] = {
    {.name = "mp_cost", .table = ParamTable::magic, .offset = 0xFC, .is = Is::number, .most = 999},
    {.name = "charge_divisor", .table = ParamTable::magic, .offset = 0xFE, .is = Is::number, .most = 999}, // more: slower
    {.name = "refill_delay", .table = ParamTable::magic, .offset = 0x104, .is = Is::number, .most = 999}, // frames
    {.name = "effect", .table = ParamTable::magic, .offset = 0x100, .is = Is::effect}, // param/sfx.prm's
    {.name = "on_the_player", .table = ParamTable::magic, .offset = 0x102, .is = Is::byte, .most = 1}, // 1: no effect, the stats
    // slash, strike, stab, fire, earth, wind, water, light, dark
    {.name = "attack", .table = ParamTable::magic, .offset = kHit, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "radius", .table = ParamTable::magic, .offset = kHit + 0x1E, .is = Is::signed_number, .most = 9999}, // centimetres
    {.name = "stun_frames", .table = ParamTable::magic, .offset = kHit + 0x25, .is = Is::byte, .most = 255},
    {.name = "knockback", .table = ParamTable::magic, .offset = kHit + 0x26, .is = Is::byte, .most = 1},
    {.name = "instant_kill_chance", .table = ParamTable::magic, .offset = kHit + 0x27, .is = Is::byte, .most = 100},
    // poison, paralysis, darkness, curse, slow, magic seal: 1 cures it
    {.name = "cures", .table = ParamTable::magic, .offset = kStats, .is = Is::number, .count = 6, .most = 1},
    {.name = "strength_bonus", .table = ParamTable::magic, .offset = kStats + 0x18, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "defence_bonus", .table = ParamTable::magic, .offset = kStats + 0x36, .is = Is::signed_number, .count = 9, .least = -999, .most = 999},
    {.name = "bonus_frames", .table = ParamTable::magic, .offset = kStats + 0x48, .is = Is::number}, // how long they last
    {.name = "heal", .table = ParamTable::magic, .offset = kStats + 0x4A, .is = Is::signed_number, .least = -999, .most = 999}, // 999: all
    {.name = "heal_at_once", .table = ParamTable::magic, .offset = kStats + 0x4C, .is = Is::signed_number, .least = -999, .most = 999},
    {.name = "heal_step_frames", .table = ParamTable::magic, .offset = kStats + 0x4E, .is = Is::signed_number, .most = 999}, // the rest a point at a time
};

// (decomp: EffectDef, effect/effect.h) an effect and what sends it out. The game counts in centimetres and thirtieths of a second
constexpr double kSpeed = 100.0 / 30, kPull = 100.0 / (30 * 30);
constexpr ParamField kEffectFields[] = {
    {.name = "speed", .table = ParamTable::effect, .offset = 0xD8, .is = Is::real, .scale = kSpeed, .least = -500, .most = 500}, // metres a second
    {.name = "gravity", .table = ParamTable::effect, .offset = 0x104, .is = Is::real, .scale = kPull, .least = -100, .most = 100}, // down, m/s a second
    {.name = "at_once", .table = ParamTable::effect, .offset = 0xA5, .is = Is::byte, .least = 1, .most = 64},
    {.name = "times", .table = ParamTable::effect, .offset = 0xA6, .is = Is::byte, .least = 1, .most = 255},
    {.name = "times_every_frames", .table = ParamTable::effect, .offset = 0xA7, .is = Is::byte, .most = 255},
    {.name = "delay_frames", .table = ParamTable::effect, .offset = 0xFD, .is = Is::byte, .most = 255},
    {.name = "rotation_spread", .table = ParamTable::effect, .offset = 0xB4, .is = Is::real, .count = 3, .most = 360}, // degrees, either way
    {.name = "place", .table = ParamTable::effect, .offset = 0xC0, .is = Is::real, .count = 3, .least = -5000, .most = 5000}, // centimetres, y down
    {.name = "place_spread", .table = ParamTable::effect, .offset = 0xCC, .is = Is::real, .count = 3, .most = 5000},
    {.name = "colours", .table = ParamTable::effect, .offset = 0x80, .is = Is::byte, .count = 16, .most = 255}, // red, green, blue, opacity, four times
    {.name = "colour_frames", .table = ParamTable::effect, .offset = 0x98, .is = Is::number, .count = 2, .most = 9999}, // of the two in between
    {.name = "frames", .table = ParamTable::effect, .offset = 0x102, .is = Is::number, .least = 1, .most = 9999}, // of its sizes and colours
    {.name = "flight_frames", .table = ParamTable::effect, .offset = 0x108, .is = Is::number, .most = 9999}, // 0: no limit
    {.name = "on_end", .table = ParamTable::effect, .offset = 0x118, .is = Is::effect},
    {.name = "then", .table = ParamTable::effect, .offset = 0x10C, .is = Is::effect, .count = 3}, // set off beside it, null: none
    {.name = "then_frames", .table = ParamTable::effect, .offset = 0x112, .is = Is::number, .count = 3, .most = 9999}, // and when
    {.name = "sound", .table = ParamTable::effect, .offset = 0x11A, .is = Is::number},
    // what they are is each way of moving's own (decomp: EffectDef)
    {.name = "turn_rate", .table = ParamTable::effect, .offset = 0xDC, .is = Is::real, .least = -10000, .most = 10000},
    {.name = "ground_height", .table = ParamTable::effect, .offset = 0xE0, .is = Is::real, .least = -10000, .most = 10000},
    {.name = "spread_angle", .table = ParamTable::effect, .offset = 0xE4, .is = Is::real, .least = -10000, .most = 10000},
    {.name = "spin_rate", .table = ParamTable::effect, .offset = 0xE8, .is = Is::real, .least = -10000, .most = 10000},
};

void put16(std::uint8_t *at, unsigned value) {
    at[0] = static_cast<std::uint8_t>(value);
    at[1] = static_cast<std::uint8_t>(value >> 8);
}

void put(const ParamField &field, std::uint8_t *at, double value) {
    const long whole = std::lround(value);
    switch (field.is) {
    case Is::byte:
        *at = static_cast<std::uint8_t>(whole);
        break;
    case Is::number:
    case Is::signed_number:
    case Is::item:
    case Is::magic:
    case Is::effect:
        put16(at, static_cast<unsigned>(whole) & 0xFFFF);
        break;
    case Is::real: {
        const auto real = static_cast<float>(value);
        std::uint32_t bits = 0;
        std::memcpy(&bits, &real, sizeof(bits));
        put16(at, bits & 0xFFFF);
        put16(at + 2, bits >> 16);
        break;
    }
    case Is::bits: {
        const unsigned mask = ((1u << field.width) - 1) << field.shift;
        *at = static_cast<std::uint8_t>((*at & ~mask) | (static_cast<unsigned>(whole) << field.shift & mask));
        break;
    }
    }
}

std::size_t size_of(Is is) {
    return is == Is::real ? 4 : is == Is::byte || is == Is::bits ? 1 : 2;
}

constexpr int kNone = 0xFFFF; // a JSON null

struct Named {
    int (Names::*ask)(std::string_view) const;
    const char *wrong;
};
Named named_by(Is is) {
    switch (is) {
    case Is::item: return {&Names::number, "there is no such item"};
    case Is::magic: return {&Names::magic, "there is no such magic"};
    case Is::effect: return {&Names::effect, "there is no such effect"};
    default: return {nullptr, ""};
    }
}

// By name, by number, or a JSON null for none; -1: there is no such thing
int number_of(const cJSON *value, const Named &named, const Names &names) {
    if (cJSON_IsNull(value)) {
        return kNone;
    }
    const std::string name = cJSON_IsString(value) ? value->valuestring : cJSON_IsNumber(value) ? std::to_string(value->valueint) : "";
    return (names.*named.ask)(name);
}

} // namespace

const TableInfo &table_info(ParamTable table) {
    return kTables[static_cast<std::size_t>(table)];
}

ParamTable table_of(int disc_item) {
    if (disc_item >= table_info(ParamTable::worn).first_item) {
        return ParamTable::worn;
    }
    return disc_item >= table_info(ParamTable::weapon).first_item ? ParamTable::weapon : ParamTable::carried;
}

std::span<const ParamField> item_fields() {
    return kFields;
}

std::span<const ParamField> creature_fields() {
    return kCreatureFields;
}

std::span<const AttackRecords> creature_attacks() {
    return kAttacks;
}

std::span<const ParamField> magic_fields() {
    return kMagicFields;
}

std::span<const ParamField> effect_fields() {
    return kEffectFields;
}

bool good_name(std::string_view name) {
    constexpr std::size_t kMostName = 48;
    return !name.empty() && name.size() <= kMostName && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    }) && !std::all_of(name.begin(), name.end(), [](char c) { return c >= '0' && c <= '9'; });
}

bool script_path(std::string_view path) {
    return path.size() > 3 && path.size() < 200 && path.ends_with(".gd") && path.front() != '/' &&
           path.find('\\') == path.npos && path.find(':') == path.npos && path.find("..") == path.npos;
}

std::string set_field(const ParamField &field, const cJSON *value, const Names &names, std::span<std::uint8_t> record) {
    const std::size_t size = size_of(field.is);
    if (field.offset + size * static_cast<std::size_t>(field.count) > record.size()) {
        return "the item has no such field";
    }
    if (field.count > 1 && (!cJSON_IsArray(value) || cJSON_GetArraySize(value) != field.count)) {
        return "it is a list of " + std::to_string(field.count) + " numbers";
    }
    if (const Named named = named_by(field.is); named.ask != nullptr) {
        std::array<int, 4> numbers{}; // (a list is whole or not at all; none has more)
        for (int i = 0; i < field.count; i++) {
            numbers[static_cast<std::size_t>(i)] = number_of(field.count > 1 ? cJSON_GetArrayItem(value, i) : value, named, names);
            if (numbers[static_cast<std::size_t>(i)] < 0) {
                return named.wrong;
            }
        }
        for (int i = 0; i < field.count; i++) {
            put(field, record.data() + field.offset + size * static_cast<std::size_t>(i), numbers[static_cast<std::size_t>(i)]);
        }
        return "";
    }
    for (int i = 0; i < field.count; i++) {
        const cJSON *one = field.count > 1 ? cJSON_GetArrayItem(value, i) : value;
        const double given = cJSON_IsBool(one) ? (cJSON_IsTrue(one) ? 1 : 0) : cJSON_IsNumber(one) ? one->valuedouble : NAN;
        const double number = given * field.scale;
        if (!(number >= field.least && number <= field.most)) { // (NaN too)
            char range[64];
            std::snprintf(range, sizeof(range), "it goes from %g to %g", field.least / field.scale, field.most / field.scale);
            return range;
        }
        put(field, record.data() + field.offset + size * static_cast<std::size_t>(i), number);
    }
    return "";
}

} // namespace port::content
