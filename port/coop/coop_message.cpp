// (coop_message.hpp)
#include "coop_message.hpp"

#include "coop_bytes.hpp"

#include <algorithm>
#include <type_traits>

namespace port::coop {
namespace {

constexpr std::uint8_t message_version = 10;

bool between(std::uint8_t value, int first, int next) {
    return value >= first && value < next;
}

// The bytes of the UTF-8 character that starts here, 0 when it is none, is written longer than needed, or is a control
// character or one that changes the direction of the text around it
std::size_t character_bytes(std::string_view text) {
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(text[i]); };
    const unsigned first = byte(0);
    if (first < 0x80)
        return first >= 0x20 && first != 0x7F ? 1 : 0;
    const std::size_t count = first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : 2;
    if (first < 0xC2 || first > 0xF4 || text.size() < count)
        return 0;
    std::uint32_t code = first & (0x7Fu >> count);
    for (std::size_t i = 1; i < count; ++i) {
        if ((byte(i) & 0xC0) != 0x80)
            return 0;
        code = code << 6 | (byte(i) & 0x3F);
    }
    const bool overlong = (count == 3 && code < 0x800) || (count == 4 && code < 0x10000);
    const bool hidden = code < 0xA0 || (code >= 0x200B && code <= 0x200F) || (code >= 0x2028 && code <= 0x202E) ||
                        (code >= 0x2060 && code <= 0x206F) || code == 0xFEFF;
    return overlong || hidden || (code >= 0xD800 && code < 0xE000) || code > 0x10FFFF ? 0 : count;
}

void put_place(ByteWriter &out, const std::array<float, 3> &place, float heading) {
    for (const float axis : place)
        out.f32(axis);
    out.f32(heading);
}

void take_place(ByteReader &in, std::array<float, 3> &place, float &heading) {
    for (float &axis : place)
        axis = in.f32(place_most);
    heading = in.f32(angle_most);
}

void put(ByteWriter &out, const Worn &worn) {
    for (const std::uint8_t number : {worn.weapon, worn.shield, worn.head, worn.body, worn.arms, worn.legs})
        out.u8(number);
}

bool take(ByteReader &in, Worn &worn) {
    for (std::uint8_t *number : {&worn.weapon, &worn.shield, &worn.head, &worn.body, &worn.arms, &worn.legs})
        *number = in.u8();
    return in.ok() && worn_valid(worn);
}

// ---- A writer and a reader for each kind ------------------------------------------------------------------------

void put(ByteWriter &out, const Hello &hello) {
    out.text(hello.name);
    out.u32(static_cast<std::uint32_t>(hello.install));
    out.u32(static_cast<std::uint32_t>(hello.install >> 32));
}
bool take(ByteReader &in, Hello &hello) {
    hello.name = in.text();
    hello.install = in.u32();
    hello.install |= std::uint64_t{in.u32()} << 32;
    return in.ok() && name_valid(hello.name);
}

void put(ByteWriter &out, const Welcome &welcome) {
    out.u32(welcome.world);
    out.u8(welcome.map);
    put_place(out, welcome.place, welcome.heading);
    out.u16(welcome.wipes);
}
bool take(ByteReader &in, Welcome &welcome) {
    welcome.world = in.u32();
    welcome.map = in.u8();
    take_place(in, welcome.place, welcome.heading);
    welcome.wipes = in.u16();
    return in.ok() && welcome.map < map_tags;
}

void put(ByteWriter &out, const World &world) { out.raw(world.runs); }
bool take(ByteReader &in, World &world) {
    const auto runs = in.raw(in.left());
    world.runs.assign(runs.begin(), runs.end());
    return !runs.empty() && runs.size() <= world_bytes_most; // (what the runs say: coop_world.hpp)
}

void put(ByteWriter &out, const Pose &pose) {
    out.u16(pose.number);
    out.u32(pose.told_ms);
    out.u8(pose.map);
    put_place(out, pose.place, pose.heading);
    out.u8(pose.act);
    out.u8(pose.act_count);
    out.u8(pose.act_frame);
    out.f32(pose.look);
    out.u8(pose.hurt ? 1 : 0);
    out.u8(pose.health);
    out.u8(pose.fighting ? 1 : 0);
    put(out, pose.worn);
}
bool take(ByteReader &in, Pose &pose) {
    pose.number = in.u16();
    pose.told_ms = in.u32();
    pose.map = in.u8();
    take_place(in, pose.place, pose.heading);
    pose.act = in.u8();
    pose.act_count = in.u8();
    pose.act_frame = in.u8();
    pose.look = in.f32(angle_most);
    const std::uint8_t hurt = in.u8();
    pose.hurt = hurt == 1;
    pose.health = in.u8();
    const std::uint8_t fighting = in.u8();
    pose.fighting = fighting == 1;
    return take(in, pose.worn) && pose.map < map_tags && pose.act < acts && hurt <= 1 && fighting <= 1 && pose.health <= 100;
}

void put(ByteWriter &out, const Creatures &creatures) {
    out.u16(creatures.number);
    out.u8(creatures.map);
    out.u8(static_cast<std::uint8_t>(creatures.creatures.size()));
    for (const Creature &each : creatures.creatures) {
        out.u8(each.spawn);
        out.u8(each.type);
        put_place(out, each.place, each.heading);
        out.u8(each.motion);
        out.u8(each.motion_count);
        out.u16(each.hit_points);
        out.u16(each.distance);
    }
}
bool take(ByteReader &in, Creatures &creatures) {
    creatures.number = in.u16();
    creatures.map = in.u8();
    const std::uint8_t count = in.u8();
    if (!in.ok() || creatures.map >= map_tags || count == 0 || count > creatures_most)
        return false;
    std::array<bool, spawns_of_map> named{};
    for (int i = 0; i < count; ++i) {
        Creature each;
        each.spawn = in.u8();
        each.type = in.u8();
        take_place(in, each.place, each.heading);
        each.motion = in.u8();
        each.motion_count = in.u8();
        each.hit_points = in.u16();
        each.distance = in.u16();
        if (!in.ok() || each.spawn >= spawns_of_map || named[each.spawn])
            return false;
        named[each.spawn] = true;
        creatures.creatures.push_back(each);
    }
    return true;
}

void put(ByteWriter &out, const Hit &hit) {
    out.u8(hit.map);
    out.u8(hit.spawn);
    out.u8(hit.type);
    out.u16(hit.damage);
}
bool take(ByteReader &in, Hit &hit) {
    hit.map = in.u8();
    hit.spawn = in.u8();
    hit.type = in.u8();
    hit.damage = in.u16();
    return in.ok() && hit.map < map_tags && hit.spawn < spawns_of_map && hit.damage >= 1 && hit.damage <= 9999;
}

void put(ByteWriter &out, const Shot &shot) {
    out.u8(shot.map);
    out.u8(shot.spawn);
    out.u8(shot.type);
    out.u8(shot.magic);
    put_place(out, shot.place, shot.heading);
    out.f32(shot.pitch);
}
bool take(ByteReader &in, Shot &shot) {
    shot.map = in.u8();
    shot.spawn = in.u8();
    shot.type = in.u8();
    shot.magic = in.u8();
    take_place(in, shot.place, shot.heading);
    shot.pitch = in.f32(angle_most);
    return in.ok() && shot.map < map_tags && shot.spawn < spawns_of_map;
}

void put(ByteWriter &out, const Cast &cast) {
    out.u32(cast.told_ms);
    out.u8(cast.map);
    out.u8(cast.magic);
    out.u16(cast.strength);
    put_place(out, cast.place, cast.heading);
    out.f32(cast.pitch);
}
bool take(ByteReader &in, Cast &cast) {
    cast.told_ms = in.u32();
    cast.map = in.u8();
    cast.magic = in.u8();
    cast.strength = in.u16();
    take_place(in, cast.place, cast.heading);
    cast.pitch = in.f32(angle_most);
    return in.ok() && cast.map < map_tags && cast.magic != 0 && cast.magic < cast_magics && cast.strength <= strength_most;
}

void put(ByteWriter &out, const Rules &rules) {
    out.u8(rules.enemy_health);
    out.u8(rules.longest_wait);
    out.u8(rules.go_to_friend ? 1 : 0);
    out.u8(rules.enemy_damage);
}
bool take(ByteReader &in, Rules &rules) {
    rules.enemy_health = in.u8();
    rules.longest_wait = in.u8();
    const std::uint8_t go = in.u8();
    rules.go_to_friend = go == 1;
    rules.enemy_damage = in.u8();
    return in.ok() && rules.enemy_health < enemy_healths && rules.longest_wait < longest_waits && go <= 1 && rules.enemy_damage < enemy_damages;
}

void put(ByteWriter &out, const News &news) {
    out.u8(news.what);
    out.u16(news.item);
    out.u8(news.count);
    out.u32(static_cast<std::uint32_t>(news.gold));
}
bool take(ByteReader &in, News &news) {
    news.what = in.u8();
    news.item = in.u16();
    news.count = in.u8();
    const std::uint32_t gold = in.u32();
    if (!in.ok() || news.what >= news_kinds || news.item >= item_numbers || news.count > 99 || gold > gold_most)
        return false;
    news.gold = static_cast<std::int32_t>(gold);
    return news.item != 0 ? news.count != 0 && gold == 0 : news.count == 0 && gold != 0 && news.what == 0;
}

void put(ByteWriter &out, const Gear &gear) {
    for (const std::uint16_t item : gear)
        out.u16(item);
}
bool take(ByteReader &in, Gear &gear) {
    for (std::uint16_t &item : gear)
        item = in.u16();
    return in.ok() && gear_valid(gear);
}

void put(ByteWriter &out, const Wear &wear) { put(out, wear.gear); }
bool take(ByteReader &in, Wear &wear) { return take(in, wear.gear); }

void put(ByteWriter &out, const Seats &seats) {
    for (const std::uint64_t peer : seats.peers) {
        out.u32(static_cast<std::uint32_t>(peer));
        out.u32(static_cast<std::uint32_t>(peer >> 32));
    }
}
bool take(ByteReader &in, Seats &seats) {
    for (std::size_t i = 0; i < seats.peers.size(); ++i) {
        std::uint64_t peer = in.u32();
        peer |= std::uint64_t{in.u32()} << 32;
        if (peer != 0 && std::find(seats.peers.begin(), seats.peers.begin() + i, peer) != seats.peers.begin() + i)
            return false;
        seats.peers[i] = peer;
    }
    return in.ok() && seats.peers[0] != 0;
}

void put(ByteWriter &out, const Wearers &wearers) {
    out.u8(static_cast<std::uint8_t>(wearers.wearers.size()));
    for (const Wearer &each : wearers.wearers) {
        out.u32(static_cast<std::uint32_t>(each.peer));
        out.u32(static_cast<std::uint32_t>(each.peer >> 32));
        put(out, each.gear);
    }
}
bool take(ByteReader &in, Wearers &wearers) {
    const std::uint8_t count = in.u8();
    if (!in.ok() || count > players_most)
        return false;
    std::array<bool, item_numbers> worn{};
    for (int i = 0; i < count; ++i) {
        Wearer each;
        each.peer = in.u32();
        each.peer |= std::uint64_t{in.u32()} << 32;
        if (!take(in, each.gear) || each.peer == 0 ||
            std::ranges::any_of(wearers.wearers, [&](const Wearer &other) { return other.peer == each.peer; }))
            return false;
        for (const std::uint16_t item : each.gear) {
            if (item != 0 && worn[item])
                return false;
            worn[item] = true;
        }
        wearers.wearers.push_back(each);
    }
    return true;
}

// (what says all there is to say by its kind)
template <class Empty> void put(ByteWriter &, const Empty &) { static_assert(std::is_empty_v<Empty>); }
template <class Empty> bool take(ByteReader &, Empty &) {
    static_assert(std::is_empty_v<Empty>);
    return true;
}

template <std::size_t kind> std::optional<Message> read_kind(ByteReader &in) {
    std::variant_alternative_t<kind, Message> message;
    if (!take(in, message) || !in.done())
        return std::nullopt;
    return Message(std::move(message));
}

template <std::size_t... kinds>
std::optional<Message> read_any(ByteReader &in, std::uint8_t kind, std::index_sequence<kinds...>) {
    std::optional<Message> message;
    (void)((kind == kinds && (message = read_kind<kinds>(in), true)) || ...);
    return message;
}

} // namespace

bool worn_valid(const Worn &worn) {
    return worn.weapon < 70 && worn.shield < 30 && between(worn.head, 30, 55) && between(worn.body, 55, 80) &&
           between(worn.arms, 80, 105) && between(worn.legs, 105, 130);
}

// ItemNumber's groups, but for the first of each, which is the bare hand, head...
bool gear_valid(const Gear &gear) {
    constexpr std::array<std::uint16_t, 10> first{150, 220, 250, 275, 300, 325, 350, 360, 370, 380};
    for (std::size_t slot = 0; slot < gear.size(); ++slot)
        if (gear[slot] != 0 && (gear[slot] <= first[slot] || gear[slot] >= first[slot + 1]))
            return false;
    return true;
}

bool name_valid(std::string_view name) {
    if (name.empty() || name.size() > name_most || name.find_first_not_of(' ') == std::string_view::npos)
        return false;
    while (!name.empty()) {
        const std::size_t bytes = character_bytes(name);
        if (bytes == 0)
            return false;
        name.remove_prefix(bytes);
    }
    return true;
}

std::vector<std::uint8_t> encode(const Message &message) {
    ByteWriter out;
    out.u8(message_version);
    out.u8(static_cast<std::uint8_t>(message.index()));
    std::visit([&](const auto &each) { put(out, each); }, message);
    return out.take();
}

std::optional<Message> decode(std::span<const std::uint8_t> bytes) {
    ByteReader in(bytes);
    if (in.u8() != message_version)
        return std::nullopt;
    const std::uint8_t kind = in.u8();
    if (!in.ok())
        return std::nullopt;
    return read_any(in, kind, std::make_index_sequence<std::variant_size_v<Message>>{});
}

} // namespace port::coop
