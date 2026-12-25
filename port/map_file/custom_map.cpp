#include "custom_map.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "asset_import.hpp"
#include "gltf_read.hpp"
#include "little_endian.hpp"
#include "map_contents.hpp"
#include "map_json.hpp"
#include "model_write.hpp"
#include "script_text.hpp"
#include "texture_pack.hpp"

namespace port::map {
namespace {

static_assert(MapFile::kFileRoom == CUSTOM_MAP_MOST_BYTES);

constexpr int kFormat = 1, kSoundsOf = 99;
constexpr std::uint16_t kNone = 0xFFFF;
constexpr std::uint8_t kNoLink = 0xFF;
// Which rooms are drawn from which: each has a bit in the flag blocks. A custom map's all have this one, so all are.
constexpr std::uint8_t kSeenBit = 0;

// What is wrong with the map. Thrown and caught in this file only.
struct Wrong : std::runtime_error {
    using std::runtime_error::runtime_error;
};

void must(const Problem &problem) {
    if (!problem.empty()) {
        throw Wrong(problem);
    }
}

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
using Vec3 = std::array<float, 3>;

// ---- map.json --------------------------------------------------------------------------------------------------------
const cJSON *get(const cJSON *object, const char *name) { return cJSON_GetObjectItemCaseSensitive(object, name); }

std::string text(const cJSON *object, const char *name, const char *otherwise = "") {
    const cJSON *item = get(object, name);
    return cJSON_IsString(item) ? item->valuestring : otherwise;
}

double number(const cJSON *object, const char *name, double otherwise) {
    const cJSON *item = get(object, name);
    if (item == nullptr) {
        return otherwise;
    }
    if (!cJSON_IsNumber(item) || !std::isfinite(item->valuedouble)) {
        throw Wrong(std::string("\"") + name + "\" is not a number");
    }
    return item->valuedouble;
}

int whole(const cJSON *object, const char *name, int least, int most, int otherwise) {
    const double value = number(object, name, otherwise);
    if (get(object, name) != nullptr && (value != std::floor(value) || value < least || value > most)) {
        throw Wrong(std::string("\"") + name + "\" is not a whole number from " + std::to_string(least) + " to " + std::to_string(most));
    }
    return static_cast<int>(value);
}

Vec3 vector(const cJSON *object, const char *name, const Vec3 &otherwise) {
    const cJSON *item = get(object, name);
    if (item == nullptr) {
        return otherwise;
    }
    Vec3 out{};
    for (int i = 0; i < 3; i++) {
        const cJSON *one = cJSON_GetArrayItem(item, i);
        if (cJSON_GetArraySize(item) != 3 || !cJSON_IsNumber(one) || !std::isfinite(one->valuedouble)) {
            throw Wrong(std::string("\"") + name + "\" is not three numbers");
        }
        out[static_cast<std::size_t>(i)] = static_cast<float>(one->valuedouble);
    }
    return out;
}

template <typename Value, std::size_t N>
Value choice(const cJSON *object, const char *name, const std::array<std::pair<const char *, Value>, N> &choices, Value otherwise) {
    const std::string wanted = text(object, name);
    for (const auto &[named, value] : choices) {
        if (wanted == named) {
            return value;
        }
    }
    if (get(object, name) != nullptr) {
        throw Wrong(std::string("\"") + name + "\" cannot be \"" + wanted + "\"");
    }
    return otherwise;
}

Json read_json(const CustomMap &source) {
    Json root(cJSON_ParseWithLength(source.json, source.json_size), cJSON_Delete);
    if (!cJSON_IsObject(root.get())) {
        throw Wrong("map.json is not valid JSON");
    }
    if (number(root.get(), "format", 0) != kFormat) {
        throw Wrong("made for another Holyland (its \"format\" is not " + std::to_string(kFormat) + ")");
    }
    return root;
}

// ---- Links to other maps ---------------------------------------------------------------------------------------------
struct Link {
    int map = 0;
    Vec3 position{};                      // where that map begins, in this one
    std::optional<std::size_t> their_room; // in a map of the disc: where the way leads to
};

std::vector<Link> read_links(const cJSON *root, int self) {
    std::vector<Link> out;
    const cJSON *entry = nullptr;
    cJSON_ArrayForEach(entry, get(root, "links")) {
        Link link;
        link.map = whole(entry, "map", 0, CUSTOM_MAP_NUMBERS - 1, -1);
        if (link.map < 0 || link.map == self) {
            throw Wrong("a link that leads to no other map");
        }
        link.position = vector(entry, "position", {});
        const int room = whole(entry, "their_room", 0, 0x3FF, -1);
        if (room >= 0) {
            link.their_room = static_cast<std::size_t>(room);
        }
        out.push_back(link);
    }
    if (out.size() > CUSTOM_MAP_LINKS) {
        throw Wrong("more than " + std::to_string(CUSTOM_MAP_LINKS) + " links");
    }
    return out;
}

constexpr std::size_t kLinkSize = 16, kRoomSize = 0x80, kFlagBlockSize = 0x40;
// in a flag block: the other map's number and one of its bits, 16 pairs (decomp: MapFlagBlock)
constexpr std::size_t kPairs = 16, kPairMapsAt = 0x20, kPairBitsAt = 0x30, kBlockBits = 0x100;
constexpr std::size_t kRoomBitAt = 0x38, kRoomWaitsAt = 0x39, kRoomLinkAt = 0x3A, kRoomFlagsAt = 0x3C;

// The game holds where this map begins in the other one: the other way round
void put_link(Blob &links, std::size_t index, int map, const Vec3 &begins_at) {
    for (std::size_t axis = 0; axis < 3; axis++) {
        put_float(links, index * kLinkSize + axis * 4, -begins_at[axis]);
    }
    put16(links, index * kLinkSize + 12, static_cast<std::uint16_t>(map));
}

// The bits of a disc map's rooms that can be seen from one of them, its own first
std::vector<std::uint8_t> bits_seen_from(const MapContents &map, std::size_t room) {
    const std::uint8_t own = map.rooms[room * kRoomSize + kRoomBitAt];
    std::vector<std::uint8_t> out = {own};
    const std::size_t block = own * kFlagBlockSize;
    for (std::size_t bit = 0; bit < kBlockBits && block + kFlagBlockSize <= map.flag_blocks.size(); bit++) {
        if (bit != own && (map.flag_blocks[block + bit / 8] >> bit % 8 & 1) != 0) {
            out.push_back(static_cast<std::uint8_t>(bit));
        }
    }
    return out;
}

// Puts (map, bit) in a free pair of a flag block; false: none is free. One that says what another before it does, or is
// about the map the block is in, is free: the disc's maps fill theirs with such.
bool add_pair(std::span<std::uint8_t> block, int self, int map, std::uint8_t bit) {
    for (std::size_t i = 0; i < kPairs; i++) {
        const std::uint8_t there = block[kPairMapsAt + i], there_bit = block[kPairBitsAt + i];
        bool again = false;
        for (std::size_t k = 0; k < i; k++) {
            again = again || (block[kPairMapsAt + k] == there && block[kPairBitsAt + k] == there_bit);
        }
        if (there == map && there_bit == bit) {
            return true;
        }
        if (there == 0xFF || there == self || again) {
            block[kPairMapsAt + i] = static_cast<std::uint8_t>(map);
            block[kPairBitsAt + i] = bit;
            return true;
        }
    }
    return false;
}

// ---- Materials -------------------------------------------------------------------------------------------------------
enum class Draw { solid, cutout, mixed, added };
enum class Touch { automatic, none, floor, wall, ceiling, water, hazard, barrier };

struct Material {
    Draw draw = Draw::cutout; // (a picture without clear parts is the same either way)
    Touch touch = Touch::automatic;
    std::uint8_t sound = 0;
};

Material read_material(const cJSON *materials, const Surface &surface) {
    constexpr std::array<std::pair<const char *, Draw>, 4> kDraws = {
        {{"solid", Draw::solid}, {"cutout", Draw::cutout}, {"mixed", Draw::mixed}, {"added", Draw::added}}};
    constexpr std::array<std::pair<const char *, Touch>, 8> kTouches = {
        {{"auto", Touch::automatic}, {"none", Touch::none}, {"floor", Touch::floor}, {"wall", Touch::wall},
         {"ceiling", Touch::ceiling}, {"water", Touch::water}, {"hazard", Touch::hazard}, {"barrier", Touch::barrier}}};
    const cJSON *entry = get(materials, surface.name.c_str());
    Material out;
    try {
        out.draw = choice(entry, "draw", kDraws, surface.blending == Blending::mixed ? Draw::mixed : Draw::cutout);
        out.touch = choice(entry, "collision", kTouches, out.draw == Draw::added ? Touch::none : Touch::automatic);
        out.sound = static_cast<std::uint8_t>(whole(entry, "sound", 0, 255, 0));
    } catch (const Wrong &wrong) {
        throw Wrong("material \"" + surface.name + "\": " + wrong.what());
    }
    return out;
}

Blending blending_of(Draw draw) {
    return draw == Draw::mixed ? Blending::mixed : draw == Draw::added ? Blending::added : Blending::none;
}

// A picture as a way of drawing wants its clear parts: none, or wholly clear and the rest solid
Picture picture_for(const Picture &picture, Draw draw) {
    Picture out = picture;
    for (std::size_t i = 3; i < out.rgba.size() && draw != Draw::mixed; i += 4) {
        constexpr std::uint8_t kHalf = 128;
        out.rgba[i] = draw == Draw::cutout && out.rgba[i] < kHalf ? 0 : 255;
    }
    return out;
}

// ---- Rooms -----------------------------------------------------------------------------------------------------------
enum class RoomKind { room, sky, late };

struct Box {
    Vec3 low, high;
    Box() {
        low.fill(std::numeric_limits<float>::max());
        high.fill(std::numeric_limits<float>::lowest());
    }
    void take(const Vec3 &point) {
        for (std::size_t i = 0; i < 3; i++) {
            low[i] = std::min(low[i], point[i]);
            high[i] = std::max(high[i], point[i]);
        }
    }
    bool empty() const { return low[0] > high[0]; }
};

struct Room {
    std::string name;
    const Model *model = nullptr;
    std::vector<CollisionTriangle> collision; // where they are in the map
    RoomKind kind = RoomKind::room;
    std::uint8_t fog = 0, light = 0, id = 0, link = kNoLink;
    bool waits = false;
};

constexpr std::string_view kCollisionName = "_collision";

class Builder {
public:
    Builder(const CustomMap &source, DiscFiles &disc, const MapGame &game)
        : self_(source.map), disc_(disc), game_(game), root_(read_json(source)) {
        std::string error;
        auto geometry = read_glb({source.glb, source.glb_size}, &error);
        if (!geometry) {
            throw Wrong("map.glb: " + error);
        }
        geometry_ = std::move(*geometry);
        links_ = read_links(root_.get(), self_);
        must(number_items(root_.get(), game_.item_number, game_.creature_number));
    }

    // The objects' scripts, once built
    const std::vector<ObjectBehaviour> &behaviours() const { return behaviours_; }

    Blob build() {
        take_sounds();
        find_rooms();
        find_collision();
        write_fogs();
        write_rooms();
        write_links();
        add_records();
        write_script();
        return finish();
    }

private:
    const cJSON *part(const char *name) const { return get(root_.get(), name); }

    // The header's numbers that nothing here names, the sounds and the music are the disc's map's
    void take_sounds() {
        const int number_of = whole(root_.get(), "sounds_of", 0, CUSTOM_MAP_NUMBERS - 1, kSoundsOf);
        const MapContents *from = disc_.map(number_of);
        if (from == nullptr) {
            throw Wrong("\"sounds_of\": the disc has no map " + std::to_string(number_of));
        }
        out_.header = from->header;
        out_.sound_bank = from->sound_bank;
        constexpr std::size_t kColoursAt = 0x50, kColoursSize = 0x20, kObjectsBeforeAt = 0x46, kDrawDistanceAt = 0x7C;
        std::fill_n(out_.header.begin() + kColoursAt, kColoursSize, std::uint8_t{0}); // and where the player starts
        put16(out_.header, kObjectsBeforeAt, 0);
        put32(out_.header, kDrawDistanceAt, 0);
        constexpr std::size_t kMusicAt = 0x70;
        if (get(part("settings"), "music") != nullptr) {
            const int track = whole(part("settings"), "music", 0, 127, 0);
            std::array<char, 24> name{};
            std::snprintf(name.data(), name.size(), "snd/bgm%03d.sq", track);
            if (disc_.file(name.data()).empty()) {
                throw Wrong("\"music\": the disc has no " + std::string(name.data()));
            }
            out_.header[kMusicAt] = static_cast<std::uint8_t>(track);
        }
    }

    void find_rooms() {
        constexpr std::array<std::pair<const char *, RoomKind>, 3> kKinds = {
            {{"room", RoomKind::room}, {"sky", RoomKind::sky}, {"late", RoomKind::late}}};
        std::map<std::string, bool> named;
        for (const Model &model : geometry_.models.models) {
            if (model.name.ends_with(kCollisionName)) {
                continue;
            }
            if (!named.emplace(model.name, true).second) {
                throw Wrong("two rooms named \"" + model.name + "\"");
            }
            const cJSON *entry = get(part("rooms"), model.name.c_str());
            Room room;
            room.name = model.name;
            room.model = &model;
            try {
                room.kind = choice(entry, "kind", kKinds, RoomKind::room);
                room.fog = static_cast<std::uint8_t>(whole(entry, "fog", 0, 31, 0));
                room.light = static_cast<std::uint8_t>(whole(entry, "light", 0, 31, 0));
                room.id = static_cast<std::uint8_t>(whole(entry, "id", 1, 255, 0));
                room.link = static_cast<std::uint8_t>(whole(entry, "link", 0, static_cast<int>(links_.size()) - 1, kNoLink));
                const cJSON *waits = get(entry, "waits");
                room.waits = waits != nullptr ? cJSON_IsTrue(waits) : room.link != kNoLink;
            } catch (const Wrong &wrong) {
                throw Wrong("room \"" + room.name + "\": " + wrong.what());
            }
            rooms_.push_back(std::move(room));
        }
        const cJSON *entry = nullptr;
        cJSON_ArrayForEach(entry, part("rooms")) {
            if (!named.contains(entry->string)) {
                throw Wrong("map.glb has no room \"" + std::string(entry->string) + "\"");
            }
        }
        if (rooms_.empty()) {
            throw Wrong("map.glb has no room");
        }
    }

    // ---- What is walked on and into ----
    const Model &collision_model(const Room &room) const {
        for (const Model &model : geometry_.models.models) {
            if (model.name == room.name + std::string(kCollisionName)) {
                return model;
            }
        }
        return *room.model;
    }

    // Those its maker did not say are sorted all together: a step may lead up to another room's floor
    void find_collision() {
        struct Place {
            std::size_t room, index;
        };
        std::vector<CollisionTriangle> unsorted;
        std::vector<Place> places;
        for (std::size_t i = 0; i < rooms_.size(); i++) {
            Room &room = rooms_[i];
            if (room.kind == RoomKind::sky) {
                continue;
            }
            for (const Surface &surface : collision_model(room).surfaces) {
                const Material material = read_material(part("materials"), surface);
                for (std::size_t k = 0; k + 2 < surface.triangles.size() && material.touch != Touch::none; k += 3) {
                    room.collision.push_back(collision_triangle(surface, k, material));
                    if (material.touch == Touch::automatic) {
                        unsorted.push_back(room.collision.back());
                        places.push_back({i, room.collision.size() - 1});
                    }
                }
            }
        }
        sort_collision(unsorted);
        for (std::size_t i = 0; i < places.size(); i++) {
            rooms_[places[i].room].collision[places[i].index].list = unsorted[i].list;
        }
    }

    static CollisionTriangle collision_triangle(const Surface &surface, std::size_t first, const Material &material) {
        CollisionTriangle out;
        for (std::size_t corner = 0; corner < 3; corner++) {
            out.corners[corner] = surface.vertices[surface.triangles[first + corner]].position;
        }
        out.kind = material.sound;
        switch (material.touch) {
        case Touch::wall: out.list = CollisionList::wall; break;
        case Touch::ceiling: out.list = CollisionList::second_wall; break;
        case Touch::water: out.list = CollisionList::water; break;
        case Touch::hazard: out.list = CollisionList::hazard; break;
        case Touch::barrier: out.list = CollisionList::barrier; break;
        default: out.list = CollisionList::floor; break;
        }
        return out;
    }

    // ---- What is seen ----
    using PictureKey = std::tuple<int, Draw, TextureUse>; // the picture's number, -1 none

    static TextureUse use_of(const Room &room) {
        return room.kind == RoomKind::late ? TextureUse::late_rooms : TextureUse::rooms;
    }

    void pack_pictures() {
        const Picture white{16, 16, std::vector<std::uint8_t>(std::size_t{16} * 16 * 4, 255)};
        for (const Room &room : rooms_) {
            for (const Surface &surface : room.model->surfaces) {
                tex0_.emplace(PictureKey{surface.picture, read_material(part("materials"), surface).draw, use_of(room)}, 0);
            }
        }
        std::vector<Picture> pictures;
        for (const auto &[key, unused] : tex0_) {
            const int index = std::get<int>(key);
            pictures.push_back(picture_for(index < 0 ? white : geometry_.models.pictures[static_cast<std::size_t>(index)], std::get<Draw>(key)));
        }
        std::vector<PackRequest> requests;
        for (const auto &[key, unused] : tex0_) {
            requests.push_back({&pictures[requests.size()], std::get<TextureUse>(key)});
        }
        std::string error;
        const auto pack = pack_textures(requests, &error);
        if (!pack) {
            throw Wrong("its textures: " + error);
        }
        if (pack->halvings > 0) {
            std::fprintf(stderr, "[mods]   map %03d: its textures are more than the game has room for (%zu pixels); the "
                                 "largest are made smaller\n", self_, kTexturePixels);
        }
        out_.texture_packets = pack->packets;
        std::size_t next = 0;
        for (auto &[key, tex0] : tex0_) {
            tex0 = pack->tex0[next++];
        }
    }

    void write_rooms() {
        pack_pictures();
        for (const Room &room : rooms_) {
            write_room(room);
        }
        if (out_.rooms.size() / kRoomSize > list_info(ListId::rooms).room) {
            throw Wrong("more rooms than the game's " + std::to_string(list_info(ListId::rooms).room));
        }
    }

    void write_room(const Room &room) {
        Box box;
        for (const Surface &surface : room.model->surfaces) {
            for (const Vertex &vertex : surface.vertices) {
                box.take(vertex.position);
            }
        }
        for (const CollisionTriangle &t : room.collision) {
            std::for_each(t.corners.begin(), t.corners.end(), [&](const Vec3 &corner) { box.take(corner); });
        }
        if (box.empty()) {
            throw Wrong("room \"" + room.name + "\" has nothing in it");
        }
        Vec3 middle{};
        for (std::size_t i = 0; i < 3; i++) {
            middle[i] = std::round((box.low[i] + box.high[i]) / 2);
            if (!(box.high[i] - middle[i] <= kModelReach)) {
                throw Wrong("room \"" + room.name + "\" is larger than 640 m");
            }
        }
        if (room.kind == RoomKind::sky) {
            middle[1] = 0; // (it goes where the player does: its own height stays)
        }
        std::vector<CollisionTriangle> collision = room.collision;
        for (CollisionTriangle &t : collision) {
            for (Vec3 &corner : t.corners) {
                for (std::size_t i = 0; i < 3; i++) {
                    corner[i] -= middle[i];
                }
            }
        }
        const std::vector<Blob> meshes = write_collision(collision);
        add_room_record(room, middle, box, add_room_model(room, middle), meshes.empty() ? nullptr : &meshes[0]);
        for (std::size_t i = 1; i < meshes.size(); i++) { // a record has one mesh: the others are in records with only that
            add_room_record(room, middle, box, kNone, &meshes[i]);
        }
    }

    std::uint16_t add_room_model(const Room &room, const Vec3 &middle) {
        std::vector<std::vector<Vertex>> moved;
        for (const Surface &surface : room.model->surfaces) {
            moved.push_back(surface.vertices);
            for (Vertex &vertex : moved.back()) {
                for (std::size_t i = 0; i < 3; i++) {
                    vertex.position[i] -= middle[i];
                }
            }
        }
        std::vector<ModelSurface> surfaces;
        for (std::size_t i = 0; i < moved.size(); i++) {
            const Surface &surface = room.model->surfaces[i];
            const Draw draw = read_material(part("materials"), surface).draw;
            if (!surface.triangles.empty()) {
                surfaces.push_back({tex0_.at({surface.picture, draw, use_of(room)}), blending_of(draw), moved[i], surface.triangles});
            }
        }
        if (surfaces.empty()) {
            return kNone;
        }
        auto model = write_model(surfaces, room.kind == RoomKind::sky ? kFarEdge_cm : kRoomEdge_cm);
        if (!model) {
            throw Wrong("room \"" + room.name + "\" is more than a map has room for: it is too large, or a texture repeats "
                        "too often in it");
        }
        out_.room_models.push_back(std::move(*model));
        return static_cast<std::uint16_t>(out_.room_models.size() - 1);
    }

    void add_room_record(const Room &room, const Vec3 &middle, const Box &box, std::uint16_t model, const Blob *mesh) {
        constexpr std::uint32_t kLate = 1, kNotFound = 0x02000000, kSky = 0x80000000; // (not found: no one is in it)
        const std::size_t at = out_.rooms.size();
        out_.rooms.resize(at + kRoomSize);
        const std::span<std::uint8_t> record = std::span(out_.rooms).subspan(at);
        for (std::size_t i = 0; i < 3; i++) {
            put_float(record, i * 4, middle[i]);
            put_float(record, 0x20 + i * 4, 1.0F);
            // The box it is drawn by. The game cuts up triangles close to the eye, but not when all of the box's corners
            // are as close or behind it (Map_ClassifyRecordOnScreen): so it reaches past the walls.
            constexpr float kPastWalls = 500.0F, kEverywhere = 1e6F; // (the sky is there wherever the player looks)
            const float past = room.kind == RoomKind::sky ? kEverywhere : kPastWalls;
            put_float(record, 0x40 + i * 4, box.low[i] - past);
            put_float(record, 0x50 + i * 4, box.high[i] + past);
            put_float(record, 0x60 + i * 4, mesh != nullptr ? box.low[i] : 0.0F);
            put_float(record, 0x70 + i * 4, mesh != nullptr ? box.high[i] : 0.0F);
        }
        put16(record, 0x30, model);
        put16(record, 0x32, mesh != nullptr ? static_cast<std::uint16_t>(out_.room_collision.size()) : kNone);
        record[0x34] = room.fog;
        record[0x35] = room.light;
        record[kRoomBitAt] = kSeenBit;
        record[kRoomWaitsAt] = room.waits ? 1 : 0;
        record[kRoomLinkAt] = room.link;
        record[0x4E] = room.id;
        put32(record, kRoomFlagsAt, (room.kind == RoomKind::late ? kLate : 0) | (room.kind == RoomKind::sky ? kSky : 0) |
                                        (mesh == nullptr ? kNotFound : 0));
        if (mesh != nullptr) {
            out_.room_collision.push_back(*mesh);
        }
    }

    // ---- Fog: what is left of a colour `d` away is near + far / d, 255 all of it ----
    void write_fogs() {
        constexpr std::size_t kFogs = 32, kFogSize = 0x20;
        const cJSON *fogs = part("fogs");
        if (cJSON_GetArraySize(fogs) > static_cast<int>(kFogs)) {
            throw Wrong("more than " + std::to_string(kFogs) + " fogs");
        }
        for (std::size_t i = 0; i < kFogs; i++) {
            const cJSON *fog = cJSON_GetArrayItem(fogs, static_cast<int>(i));
            const double near = number(fog, "near", 4000), far = number(fog, "far", 60000);
            const Vec3 colour = vector(fog, "color", vector(part("settings"), "fog_color", {}));
            if (!(near >= 0 && far > near)) {
                throw Wrong("a fog whose \"far\" is not beyond its \"near\"");
            }
            put_float(out_.settings, i * kFogSize + 8, static_cast<float>(-255 * near / (far - near)));
            put_float(out_.settings, i * kFogSize + 12, static_cast<float>(255 * near * far / (far - near)));
            for (std::size_t c = 0; c < 3; c++) {
                out_.settings[i * kFogSize + 16 + c] = static_cast<std::uint8_t>(std::clamp(colour[c], 0.0F, 255.0F));
            }
        }
    }

    void write_links() {
        out_.flag_blocks.assign(kFlagBlockSize, 0);
        std::fill_n(out_.flag_blocks.begin() + kPairMapsAt, kPairs * 2, std::uint8_t{0xFF});
        out_.flag_blocks[kSeenBit / 8] = 1U << kSeenBit % 8;
        const std::size_t share = kPairs / std::max<std::size_t>(1, std::min(links_.size(), kPairs));
        for (std::size_t i = 0; i < links_.size(); i++) {
            const Link &link = links_[i];
            put_link(out_.links, i, link.map, link.position);
            std::vector<std::uint8_t> bits = {kSeenBit}; // (another custom map: all of it)
            if (link.their_room) {
                const MapContents *to = disc_.map(link.map);
                if (to == nullptr || *link.their_room >= to->rooms.size() / kRoomSize) {
                    throw Wrong("a link to a room that map " + std::to_string(link.map) + " does not have");
                }
                bits = bits_seen_from(*to, *link.their_room);
            }
            bits.resize(std::min(bits.size(), share));
            for (const std::uint8_t bit : bits) {
                add_pair(out_.flag_blocks, self_, link.map, bit);
            }
        }
    }

    // ---- Objects, enemies and items ----
    void add_records() {
        constexpr std::size_t kThresholdsAt = 0x40;
        std::fill_n(out_.item_tables.begin() + kThresholdsAt, 16, std::uint8_t{100}); // every group of items is there
        for (const ListId list : {ListId::objects, ListId::enemies}) {
            const cJSON *entry = nullptr;
            cJSON_ArrayForEach(entry, part(std::string(list_info(list).name).c_str())) {
                const cJSON *of = get(entry, "copy_of");
                const auto map = whole_number(cJSON_GetArrayItem(of, 0)), index = whole_number(cJSON_GetArrayItem(of, 1));
                if (cJSON_GetArraySize(of) != 2 || !map || !index) {
                    throw Wrong(std::string(list_info(list).name) + ": \"copy_of\" is not [map, number]");
                }
                must(import_record(disc_, out_, list, static_cast<int>(*map), *index));
            }
        }
        const cJSON *items = part("items");
        if (cJSON_GetArraySize(items) > static_cast<int>(list_info(ListId::items).room)) {
            throw Wrong("more than the game's " + std::to_string(list_info(ListId::items).room) + " items");
        }
        for (int i = 0; i < cJSON_GetArraySize(items); i++) {
            add_item(static_cast<std::uint8_t>(i + 1));
        }
    }

    void add_item(std::uint8_t id) {
        const std::size_t at = out_.items.size();
        out_.items.resize(at + list_info(ListId::items).record_size);
        const std::span<std::uint8_t> record = std::span(out_.items).subspan(at);
        for (std::size_t i = 0; i < 4; i++) {
            put_float(record, 0x20 + i * 4, 1.0F); // its scale
        }
        put_float(record, 0x0C, 1.0F);
        put_float(record, 0x1C, 1.0F);
        field_set(record, *field_named(ListId::items, "times"), 0, 1);
        field_set(record, *field_named(ListId::items, "chance"), 0, 100);
        field_set(record, *field_named(ListId::items, "id"), 0, id);
    }

    // What the map's JSON says of each record, and the models of the items that can lie about
    void set_records(MapFile &map) {
        const cJSON *settings = part("settings"), *light = nullptr;
        if (settings != nullptr) {
            must(set_fields(map, ListId::map, 0, settings, {"music"}));
        }
        if (cJSON_GetArraySize(part("lights")) > static_cast<int>(map.count(ListId::lights))) {
            throw Wrong("more than " + std::to_string(map.count(ListId::lights)) + " lights");
        }
        std::size_t index = 0;
        cJSON_ArrayForEach(light, part("lights")) {
            must(set_fields(map, ListId::lights, index++, light));
        }
        for (const ListId list : {ListId::objects, ListId::enemies, ListId::items}) {
            const cJSON *entry = nullptr;
            index = 0;
            cJSON_ArrayForEach(entry, part(std::string(list_info(list).name).c_str())) {
                must(take_behaviour(list, index, entry, behaviours_));
                must(set_fields(map, list, index, entry, {"copy_of", "id", "behaviour"}));
                if (get(entry, "id") != nullptr) {
                    set_if_there(map, list, index, "id", whole(entry, "id", 0, 255, 0));
                }
                index++;
            }
        }
    }

    void import_item_models(const MapFile &map) {
        for (const int item : lying_items(map, disc_)) {
            must(import_item_model(disc_, out_, item));
        }
    }

    void write_lights() {
        constexpr std::size_t kLightsAt = 0x400, kLights = 32, kLightSize = 0x80; // in the settings
        constexpr float kAmbient = 0.35F, kFromAbove = 0.5F;
        for (std::size_t i = 0; i < kLights; i++) {
            const std::size_t at = kLightsAt + i * kLightSize;
            put_float(out_.settings, at + 0x10, -1.0F); // the first light: straight down
            put_float(out_.settings, at + 0x3C, 1.0F);
            for (std::size_t c = 0; c < 3; c++) {
                put_float(out_.settings, at + 0x40 + c * 4, kFromAbove);
                put_float(out_.settings, at + 0x70 + c * 4, kAmbient);
            }
            put_float(out_.settings, at + 0x7C, 1.0F);
        }
    }

    void write_script() {
        std::string error;
        const std::string source = text(root_.get(), "script");
        const bool none = source.find_first_not_of(" \t\r\n") == std::string::npos;
        const OwnMapWords own = {self_, [this](const std::string &said) { return game_.add_message(said.c_str()); },
                                 [this](const std::string &name) { return game_.item_number(name.c_str()); }};
        const auto script = script_from_text(none ? "script 32767\nend\n" : source, &error, &own);
        if (!script) {
            throw Wrong("its script, " + error);
        }
        out_.script = *script;
    }

    MapFile read_back() const {
        std::string error;
        auto map = MapFile::read(out_.write(), &error);
        if (!map) {
            throw Wrong("it could not be put together: " + error);
        }
        return std::move(*map);
    }

    Blob finish() {
        write_lights();
        {
            MapFile first = read_back();
            set_records(first);
            import_item_models(first);
        }
        MapFile map = read_back();
        set_records(map);
        if (map.work_bytes() > MapFile::kWorkRoom) {
            throw Wrong("more rooms, objects and enemies than the game has memory for");
        }
        Blob file = map.write();
        if (file.size() > MapFile::kFileRoom) {
            throw Wrong("larger than a map may be (" + std::to_string(file.size()) + " bytes of " + std::to_string(MapFile::kFileRoom) + ")");
        }
        return file;
    }

    int self_;
    DiscFiles &disc_;
    const MapGame &game_;
    std::vector<ObjectBehaviour> behaviours_;
    Json root_;
    Geometry geometry_;
    std::vector<Link> links_;
    std::vector<Room> rooms_;
    std::map<PictureKey, std::uint64_t> tex0_;
    MapContents out_;
};

// ---- The way back ----------------------------------------------------------------------------------------------------
// A link of the map that none of its rooms uses
std::size_t free_link(const MapContents &map) {
    std::array<bool, 256> used{};
    for (std::size_t at = 0; at < map.rooms.size(); at += kRoomSize) {
        used[map.rooms[at + kRoomLinkAt]] = true;
    }
    for (std::size_t i = CUSTOM_MAP_LINKS; i > 0; i--) { // (from the end: scripts may name the first)
        const bool empty = std::all_of(map.links.begin() + static_cast<std::ptrdiff_t>((i - 1) * kLinkSize),
                                       map.links.begin() + static_cast<std::ptrdiff_t>(i * kLinkSize), [](std::uint8_t b) { return b == 0; });
        if (!used[i - 1] && empty) {
            return i - 1;
        }
    }
    throw Wrong("map has no room for another link");
}

Blob link_back(const CustomMap &source, int to, Bytes file) {
    const Json root = read_json(source);
    std::string error;
    auto map = MapContents::read(file, &error);
    if (!map) {
        throw Wrong(error);
    }
    const std::size_t blocks = map->flag_blocks.size() / kFlagBlockSize;
    for (const Link &link : read_links(root.get(), source.map)) {
        if (link.map != to || !link.their_room) {
            continue;
        }
        const std::size_t at = *link.their_room * kRoomSize;
        if (at >= map->rooms.size()) {
            throw Wrong("it has no room " + std::to_string(*link.their_room));
        }
        if (map->rooms[at + kRoomLinkAt] != kNoLink) {
            throw Wrong("its room " + std::to_string(*link.their_room) + " leads somewhere already");
        }
        const std::size_t index = free_link(*map);
        Vec3 back{};
        std::transform(link.position.begin(), link.position.end(), back.begin(), [](float v) { return -v; });
        put_link(map->links, index, source.map, back);
        map->rooms[at + kRoomLinkAt] = static_cast<std::uint8_t>(index);
        for (const std::uint8_t bit : bits_seen_from(*map, *link.their_room)) { // from there the new map is seen
            if (bit < blocks) {
                add_pair(std::span(map->flag_blocks).subspan(bit * kFlagBlockSize, kFlagBlockSize), to, source.map, kSeenBit);
            }
        }
    }
    return map->write();
}

// ---- For mods.c, in C ----
unsigned char *handed_over(const Blob &bytes, std::size_t *size) {
    auto *out = static_cast<unsigned char *>(std::malloc(bytes.size()));
    if (out != nullptr) {
        std::memcpy(out, bytes.data(), bytes.size());
        *size = bytes.size();
    }
    return out;
}

template <typename Make>
unsigned char *made_or_said(Make make, std::size_t *out_size, char *problem, std::size_t problem_size) {
    try {
        return handed_over(make(), out_size);
    } catch (const std::exception &wrong) {
        std::snprintf(problem, problem_size, "%s", wrong.what());
        return nullptr;
    }
}

} // namespace
} // namespace port::map

unsigned char *custom_map_build(const CustomMap *map, const MapGame *game, size_t *out_size, char *problem,
                                size_t problem_size) {
    using namespace port::map;
    std::vector<ObjectBehaviour> behaviours;
    unsigned char *made = made_or_said([&] {
        DiscFiles disc(game->read_disc);
        Builder builder(*map, disc, *game);
        Blob file = builder.build();
        behaviours = builder.behaviours();
        return file;
    }, out_size, problem, problem_size);
    for (const ObjectBehaviour &behaviour : made != nullptr && game->object_behaviour != nullptr ? behaviours
                                                                                                    : std::vector<ObjectBehaviour>{}) {
        game->object_behaviour(map->mod != nullptr ? map->mod : "", map->map, static_cast<int>(behaviour.object),
                               behaviour.script.c_str());
    }
    return made;
}

int custom_map_links_back(const CustomMap *map, int maps[CUSTOM_MAP_LINKS]) {
    using namespace port::map;
    int count = 0;
    try {
        const Json root = read_json(*map);
        for (const Link &link : read_links(root.get(), map->map)) {
            if (link.their_room && std::find(maps, maps + count, link.map) == maps + count) {
                maps[count++] = link.map;
            }
        }
    } catch (const std::exception &) {
        return 0; // (custom_map_build has said what is wrong)
    }
    return count;
}

unsigned char *custom_map_link_back(const CustomMap *map, int to, const unsigned char *file, size_t size,
                                    size_t *out_size, char *problem, size_t problem_size) {
    using namespace port::map;
    return made_or_said([&] { return link_back(*map, to, {file, size}); }, out_size, problem, problem_size);
}

int custom_map_title(const char *json, size_t json_size, char *title, size_t title_size) {
    using namespace port::map;
    const Json root(cJSON_ParseWithLength(json, json_size), cJSON_Delete);
    const cJSON *named = get(root.get(), "title");
    if (!cJSON_IsString(named) || named->valuestring[0] == 0) {
        return 0;
    }
    std::snprintf(title, title_size, "%s", named->valuestring);
    return 1;
}
