#include "map_models.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <tuple>

#include "little_endian.hpp"
#include "part_pose.hpp"

namespace port::map {
namespace {

constexpr std::uint16_t kNone = 0xFFFF;
constexpr std::uint32_t kNoTriangle = 0x8000; // on a vertex: the strip's last three points are not a triangle

std::array<float, 3> get_vector(Bytes b, std::size_t at) {
    return {get_float(b, at), get_float(b, at + 4), get_float(b, at + 8)};
}

// ---- The parts' blocks of vertices --------------------------------------------------------------------------------
std::uint8_t scaled_colour(float gs) { // 128 leaves the texture as it is
    return static_cast<std::uint8_t>(std::clamp(gs * 255.0F / 128.0F, 0.0F, 255.0F));
}

// How a block's vertices lie (ModelPartData, 4 halfword vectors each; ModelWideData, 4 float vectors)
struct VertexFormat {
    std::size_t tex0_at, blend_at, count_at, vertices_at, vertex_size;
    Vertex (*read)(Bytes vertex);
    bool (*ends_triangle)(Bytes vertex);
    bool (*on_parent)(Bytes vertex);
};

Vertex read_packed(Bytes b) {
    const auto s = [b](std::size_t at) { return static_cast<float>(static_cast<std::int16_t>(get16(b, at))); };
    Vertex v;
    v.position = {s(0x00), s(0x02), s(0x04)};
    v.normal = {s(0x08) / 4096, s(0x0A) / 4096, s(0x0C) / 4096};
    v.uv = {s(0x10) / 4096, s(0x12) / 4096};
    v.colour = {scaled_colour(s(0x18)), scaled_colour(s(0x1A)), scaled_colour(s(0x1C)), scaled_colour(s(0x1E))};
    return v;
}

Vertex read_wide(Bytes b) {
    Vertex v;
    v.position = get_vector(b, 0x00);
    v.normal = get_vector(b, 0x10);
    v.uv = {get_float(b, 0x20), get_float(b, 0x24)};
    v.colour = {scaled_colour(get_float(b, 0x30)), scaled_colour(get_float(b, 0x34)), scaled_colour(get_float(b, 0x38)),
                scaled_colour(get_float(b, 0x3C))};
    return v;
}

constexpr VertexFormat kPacked = {0x40, 0x50, 0x70, 0x90, 0x20, read_packed,
                                  [](Bytes b) { return (get16(b, 0x0E) & kNoTriangle) == 0; },
                                  [](Bytes) { return false; }};
constexpr VertexFormat kWide = {0x30, 0x50, 0x90, 0xB0, 0x40, read_wide,
                                [](Bytes b) { return (get32(b, 0x1C) & kNoTriangle) == 0; },
                                [](Bytes b) { return get32(b, 0x2C) != 0; }};

// The model being put together: a surface for each picture and blending
class Builder {
public:
    Builder(Models &out, const TextureMemory &memory, std::string name) : out_(out), memory_(memory) {
        model_.name = std::move(name);
    }

    // A part's blocks; false when they leave the file
    bool add_part(const MapFile &map, std::size_t at, std::size_t blocks, const VertexFormat &format, const Matrix &own,
                  const Matrix &parent) {
        for (std::size_t i = 0; i < blocks; i++) {
            const auto head = map.bytes_at(at, format.vertices_at);
            if (!head) {
                return false;
            }
            const std::size_t count = get32(*head, format.count_at) & 0x7FFF;
            const auto vertices = map.bytes_at(at + format.vertices_at, count * format.vertex_size);
            if (!vertices) {
                return false;
            }
            add_block(*head, *vertices, count, format, own, parent);
            at += (std::size_t{get16(*head, 0)} + 1) * 16;
        }
        return true;
    }

    void finish() {
        for (Surface &surface : model_.surfaces) {
            settle_blending(surface);
        }
        out_.models.push_back(std::move(model_));
    }

private:
    void add_block(Bytes head, Bytes vertices, std::size_t count, const VertexFormat &format, const Matrix &own,
                   const Matrix &parent) {
        Surface &surface = surface_for(get64(head, format.tex0_at), blending_of(head, format));
        const auto first = static_cast<std::uint32_t>(surface.vertices.size());
        for (std::size_t i = 0; i < count; i++) {
            const Bytes raw = vertices.subspan(i * format.vertex_size, format.vertex_size);
            const Matrix &place = format.on_parent(raw) ? parent : own;
            Vertex vertex = format.read(raw);
            vertex.position = place.placed(vertex.position);
            vertex.normal = place.turned(vertex.normal);
            surface.vertices.push_back(vertex);
            if (i >= 2 && format.ends_triangle(raw)) {
                const auto last = first + static_cast<std::uint32_t>(i);
                surface.triangles.insert(surface.triangles.end(), {last - 2, last - 1, last});
            }
        }
    }

    static Blending blending_of(Bytes head, const VertexFormat &format) {
        constexpr std::uint32_t kBlended = 1U << 21; // in the GIF tag's high word
        if ((get32(head, format.count_at + 4) & kBlended) == 0) {
            return Blending::none;
        }
        const std::uint64_t alpha = get64(head, format.blend_at); // (A - B) * C + D
        return (alpha & 3) == 0 && (alpha >> 2 & 3) == 2 && (alpha >> 6 & 3) == 1 ? Blending::added : Blending::mixed;
    }

    Surface &surface_for(std::uint64_t tex0, Blending blending) {
        const auto [found, fresh] = surfaces_.try_emplace({tex0, blending}, model_.surfaces.size());
        if (fresh) {
            Surface surface;
            surface.blending = blending;
            surface.picture = picture_for(tex0);
            model_.surfaces.push_back(std::move(surface));
        }
        return model_.surfaces[found->second];
    }

    int picture_for(std::uint64_t tex0) {
        Picture picture = memory_.picture(tex0);
        if (picture.rgba.empty()) {
            return -1;
        }
        // the same picture is used by many rooms
        const auto same = std::find_if(out_.pictures.begin(), out_.pictures.end(), [&](const Picture &other) {
            return other.width == picture.width && other.rgba == picture.rgba;
        });
        if (same != out_.pictures.end()) {
            return static_cast<int>(same - out_.pictures.begin());
        }
        out_.pictures.push_back(std::move(picture));
        return static_cast<int>(out_.pictures.size()) - 1;
    }

    // The game asks for blending on nearly every surface; one with nothing see-through in it is drawn better without
    void settle_blending(Surface &surface) const {
        if (surface.blending != Blending::mixed) {
            return;
        }
        constexpr std::uint8_t kSolid = 250;
        const bool clear_vertex = std::any_of(surface.vertices.begin(), surface.vertices.end(),
                                              [](const Vertex &v) { return v.colour[3] < kSolid; });
        if (!clear_vertex && !has_half_clear_pixels(surface.picture)) {
            surface.blending = Blending::none;
        }
    }

    bool has_half_clear_pixels(int picture) const {
        if (picture < 0) {
            return false;
        }
        const std::vector<std::uint8_t> &rgba = out_.pictures[static_cast<std::size_t>(picture)].rgba;
        std::size_t half_clear = 0;
        for (std::size_t i = 3; i < rgba.size(); i += 4) {
            half_clear += rgba[i] > 8 && rgba[i] < 247;
        }
        return half_clear > rgba.size() / 4 / 4; // (more than a cut-out's soft edges)
    }

    Models &out_;
    const TextureMemory &memory_;
    Model model_;
    std::map<std::pair<std::uint64_t, Blending>, std::size_t> surfaces_;
};

// ---- Motions: the pose a moving model starts in (MotionFile, its first motion's first keys) -----------------------
struct Posed {
    std::vector<Matrix> parts;
};

std::optional<std::size_t> motion_file_at(const MapFile &map, std::size_t index) {
    std::size_t at = map.part_offset(MapFile::Part::object_motions);
    for (std::size_t i = 0;; i++) {
        if (i == index) {
            return at;
        }
        const auto head = map.bytes_at(at, 0x10);
        if (!head || index >= map.part_count(MapFile::Part::object_motions)) {
            return std::nullopt;
        }
        const std::size_t motions = get32(*head, 4);
        at += 0x10 + motions * 0x10;
        for (std::size_t k = 0; k < motions; k++) {
            const auto motion = map.bytes_at(at, 4);
            if (!motion || get32(*motion, 0) == 0) {
                return std::nullopt;
            }
            at += get32(*motion, 0);
        }
    }
}

std::optional<Posed> first_pose(const MapFile &map, std::size_t motion_file, std::size_t part_count) {
    const auto file = motion_file_at(map, motion_file);
    const auto head = file ? map.bytes_at(*file, 0x10) : std::nullopt;
    if (!head || get32(*head, 4) == 0) {
        return std::nullopt;
    }
    const std::size_t motion = *file + 0x10 + std::size_t{get32(*head, 4)} * 0x10;
    const auto data = map.bytes_at(motion, 0x10);
    const std::size_t parts = data ? (*data)[0x0E] : 0;
    const auto levels = map.bytes_at(motion + 0x10, parts * 0x10);
    if (!data || !levels || parts != part_count) {
        return std::nullopt;
    }
    const std::size_t vectors = motion + get32(*data, 4);
    Posed out;
    out.parts.resize(parts);
    for (std::size_t i = 0; i < parts; i++) {
        const auto key = map.bytes_at(motion + get32(*levels, i * 0x10 + 8), 0x12);
        if (get32(*levels, i * 0x10 + 8) == 0 || !key) {
            return std::nullopt;
        }
        Pose pose;
        for (const auto &[to, at] : {std::pair{&pose.position, 0x04}, std::pair{&pose.rotation, 0x0A},
                                     std::pair{&pose.scale, 0x10}}) {
            const auto vector = map.bytes_at(vectors + std::size_t{get16(*key, static_cast<std::size_t>(at))} * 12, 12);
            if (!vector) {
                return std::nullopt;
            }
            *to = get_vector(*vector, 0);
        }
        out.parts[i] = pose.matrix();
    }
    // each part's children hang off it: a parent comes before its children
    for (std::size_t i = 0; i < parts; i++) {
        std::size_t child = (*levels)[i * 0x10 + 3];
        for (std::size_t guard = 0; child != 0 && child < parts && guard < parts; guard++) {
            if (child > i) {
                out.parts[child] = out.parts[i] * out.parts[child];
            }
            child = (*levels)[child * 0x10 + 4];
        }
    }
    return out;
}

// ---- The models ------------------------------------------------------------------------------------------------------
// PosedModelFile: each part with its own pose. Returns false when it leaves the file.
bool add_posed(const MapFile &map, std::size_t at, const std::optional<Posed> &pose, Builder &builder) {
    const auto head = map.bytes_at(at, 0x10);
    const std::size_t parts = head ? get16(*head, 4) : 0;
    const auto table = map.bytes_at(at + 0x10, parts * 0x30);
    if (!head || !table) {
        return false;
    }
    for (std::size_t i = 0; i < parts; i++) {
        const std::size_t part = i * 0x30;
        const Pose rest = {get_vector(*table, part), get_vector(*table, part + 0x0C), get_vector(*table, part + 0x18)};
        const Matrix place = pose ? pose->parts[i] : rest.matrix();
        if (!builder.add_part(map, at + get32(*table, part + 0x24), get16(*table, part + 0x28), kPacked, place, place)) {
            return false;
        }
    }
    return true;
}

// ModelFile: the parts' poses are the motion's
bool add_jointed(const MapFile &map, std::size_t at, const std::optional<Posed> &pose, Builder &builder) {
    const auto head = map.bytes_at(at, 0x10);
    const std::size_t parts = head ? get16(*head, 4) : 0;
    const auto table = map.bytes_at(at + 0x210, parts * 0x10);
    if (!head || !table) {
        return false;
    }
    for (std::size_t i = 0; i < parts; i++) {
        const std::size_t part = i * 0x10, parent = (*table)[part + 7];
        const Matrix own = pose ? pose->parts[i] : Matrix{};
        const Matrix parents = pose && parent < parts ? pose->parts[parent] : own;
        if (!builder.add_part(map, at + get32(*table, part), get16(*table, part + 4), kWide, own, parents)) {
            return false;
        }
    }
    return true;
}

std::size_t part_count_at(const MapFile &map, std::size_t at) {
    const auto head = map.bytes_at(at, 8);
    return head ? get16(*head, 4) : 0;
}

void add_rooms(const MapFile &map, Models &out) {
    constexpr std::uint32_t kDrawnLate = 1; // the room's flag: drawn after the others, with another packet of textures
    TextureMemory first, late;
    for (const int packet : {0, 1, 5}) {
        first.upload_map_packet(map, packet);
    }
    late = first;
    late.upload_map_packet(map, 2);
    late.upload_map_packet(map, 5);

    std::vector<bool> is_late(map.part_count(MapFile::Part::room_models));
    for (std::size_t i = 0; i < map.count(ListId::rooms); i++) {
        const Bytes room = map.record(ListId::rooms, i);
        const std::size_t model = get16(room, 0x30);
        if (model < is_late.size() && (get32(room, 0x3C) & kDrawnLate)) {
            is_late[model] = true;
        }
    }
    std::size_t at = map.part_offset(MapFile::Part::room_models);
    for (std::size_t i = 0; i < is_late.size(); i++) {
        const auto size = map.bytes_at(at, 4);
        if (!size) {
            return;
        }
        Builder builder(out, is_late[i] ? late : first, "room_" + std::to_string(i));
        if (add_posed(map, at, std::nullopt, builder)) {
            builder.finish();
        }
        at += get32(*size, 0);
    }
}

// The motion the first object with the model plays, as its file's number
std::size_t motion_of(const MapFile &map, std::size_t model, bool jointed, const std::vector<bool> &object_is_jointed) {
    for (std::size_t i = 0; i < map.count(ListId::objects); i++) {
        const Bytes object = map.record(ListId::objects, i);
        if (object_is_jointed[i] == jointed && get16(object, 0x32) == model) {
            return get16(object, 0x36);
        }
    }
    return kNone;
}

void add_objects(const MapFile &map, bool jointed, const std::vector<bool> &object_is_jointed, Models &out) {
    const MapFile::Part part = jointed ? MapFile::Part::jointed_models : MapFile::Part::plain_models;
    TextureMemory shared;
    if (jointed) {
        shared.upload_map_packet(map, 3);
        shared.upload_map_packet(map, 5);
    }
    std::size_t at = map.part_offset(part);
    for (std::size_t i = 0; i < map.part_count(part); i++) {
        const auto size = map.bytes_at(at, 4);
        const std::size_t texture = size ? at + get32(*size, 0) : 0;
        const auto texture_size = size ? map.bytes_at(texture, 4) : std::nullopt;
        if (!texture_size) {
            return;
        }
        TextureMemory memory = shared;
        memory.upload_table(map, texture);
        const std::size_t motion = motion_of(map, i, jointed, object_is_jointed);
        const auto pose = motion != kNone ? first_pose(map, motion, part_count_at(map, at)) : std::nullopt;
        Builder builder(out, memory, (jointed ? "jointed_" : "plain_") + std::to_string(i));
        if (jointed ? add_jointed(map, at, pose, builder) : add_posed(map, at, pose, builder)) {
            builder.finish();
        }
        at = texture + get32(*texture_size, 0);
    }
}

// ---- Collision (CollisionMesh: strips that name points by number) ---------------------------------------------------
std::optional<Model> collision_model(const MapFile &map, std::size_t at, std::string name) {
    constexpr std::array<const char *, 6> kLists = {"wall", "floor", "second_wall", "barrier", "hazard", "water"};
    const auto head = map.bytes_at(at, 0x50);
    if (!head) {
        return std::nullopt;
    }
    std::size_t points_at = at + 0x50;
    for (std::size_t i = 0; i < get32(*head, 0); i++) {
        const auto strip = map.bytes_at(points_at, 0x20);
        if (!strip) {
            return std::nullopt;
        }
        points_at += 0x20 + std::size_t{get16(*strip, 0)} * 0x10;
    }
    const std::size_t point_count = get32(*head, 0x0C);
    const auto points = map.bytes_at(points_at, point_count * 0x10);
    if (!points) {
        return std::nullopt;
    }
    Model model;
    model.name = std::move(name);
    for (std::size_t list = 0; list < kLists.size(); list++) {
        Surface surface;
        surface.name = kLists[list];
        std::size_t strip_at = at + get32(*head, 0x18 + list * 4);
        for (std::size_t s = 0; s < get16(*head, 0x38 + list * 2); s++) {
            const auto strip = map.bytes_at(strip_at, 0x20);
            const std::size_t count = strip ? get16(*strip, 0) : 0;
            const auto corners = map.bytes_at(strip_at + 0x20, count * 0x10);
            if (!strip || !corners) {
                return std::nullopt;
            }
            for (std::size_t i = 0; i < count; i++) {
                const std::size_t point = get32(*corners, i * 0x10);
                if (point >= point_count) {
                    return std::nullopt;
                }
                Vertex vertex;
                vertex.position = get_vector(*points, point * 0x10);
                surface.vertices.push_back(vertex);
                if (i >= 2) {
                    const auto last = static_cast<std::uint32_t>(surface.vertices.size() - 1);
                    surface.triangles.insert(surface.triangles.end(), {last - 2, last - 1, last});
                }
            }
            strip_at += 0x20 + count * 0x10;
        }
        if (!surface.triangles.empty()) {
            model.surfaces.push_back(std::move(surface));
        }
    }
    return model;
}

// how many room meshes there are is not in the header: as many as the rooms name
std::size_t room_collision_count(const MapFile &map) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < map.count(ListId::rooms); i++) {
        const std::uint16_t mesh = get16(map.record(ListId::rooms, i), 0x32);
        count = mesh != kNone ? std::max<std::size_t>(count, std::size_t{mesh} + 1) : count;
    }
    return count;
}

void add_collision(const MapFile &map, MapFile::Part part, std::size_t count, const std::string &name, Models &out) {
    std::size_t at = map.part_offset(part);
    for (std::size_t i = 0; i < count; i++) {
        const auto head = map.bytes_at(at, 0x50);
        if (!head || get32(*head, 0x14) == 0) {
            return;
        }
        if (auto model = collision_model(map, at, name + std::to_string(i))) {
            out.models.push_back(std::move(*model));
        }
        at += get32(*head, 0x14);
    }
}

} // namespace

Models map_models(const MapFile &map, const std::vector<bool> &object_is_jointed) {
    Models out;
    add_rooms(map, out);
    add_objects(map, false, object_is_jointed, out);
    add_objects(map, true, object_is_jointed, out);
    add_collision(map, MapFile::Part::room_collision, room_collision_count(map), "room_collision_", out);
    add_collision(map, MapFile::Part::object_collision, map.part_count(MapFile::Part::object_collision),
                  "object_collision_", out);
    return out;
}

} // namespace port::map
