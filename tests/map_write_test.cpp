// The writers of a map's parts (port/map_file): each thing written is put in a map and read back with the readers that
// read the game's own maps.
//
//   map_write_test                  the tests
//   map_write_test --maps FILE...   the game's own maps: taken apart and written the same byte for byte; every room's
//                                   model and collision made again, with the same triangles
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>

#include "little_endian.hpp"
#include "map_contents.hpp"
#include "map_models.hpp"
#include "model_write.hpp"
#include "strips.hpp"
#include "texture_pack.hpp"

namespace {

using namespace port::map;

int failed, checked;

void check(const std::string &what, bool ok) {
    checked++;
    if (!ok) {
        failed++;
    }
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
}

// ---- Triangles as they can be compared: their corners to the centimetre, in an order of their own ------------------
using Corner = std::array<int, 3>;
using Triangle = std::array<Corner, 3>;
using Triangles = std::multiset<Triangle>;

Corner corner(const std::array<float, 3> &p) {
    return {static_cast<int>(std::lround(p[0])), static_cast<int>(std::lround(p[1])), static_cast<int>(std::lround(p[2]))};
}

Triangle triangle(Corner a, Corner b, Corner c) {
    Triangle t = {a, b, c};
    std::sort(t.begin(), t.end());
    return t;
}

Triangles triangles_of(const Surface &surface) {
    Triangles out;
    for (std::size_t i = 0; i + 2 < surface.triangles.size(); i += 3) {
        const auto at = [&](std::size_t k) { return corner(surface.vertices[surface.triangles[i + k]].position); };
        const Triangle t = triangle(at(0), at(1), at(2));
        if (t[0] != t[1] && t[1] != t[2]) {
            out.insert(t);
        }
    }
    return out;
}

double area(const Triangles &triangles) {
    double sum = 0;
    for (const Triangle &t : triangles) {
        std::array<double, 3> u{}, v{};
        for (std::size_t i = 0; i < 3; i++) {
            u[i] = t[1][i] - t[0][i];
            v[i] = t[2][i] - t[0][i];
        }
        sum += std::hypot(u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]) / 2;
    }
    return sum;
}

Triangles all_triangles(const Model &model) {
    Triangles out;
    for (const Surface &surface : model.surfaces) {
        out.merge(triangles_of(surface));
    }
    return out;
}

// ---- A map with one room, read back ----------------------------------------------------------------------------------
std::optional<MapFile> one_room(MapContents contents) {
    contents.rooms.resize(0x80);
    contents.script.resize(16);
    contents.sound_bank.resize(16);
    std::string error;
    auto map = MapFile::read(contents.write(), &error);
    check("the map it is in reads", map.has_value());
    return map;
}

Vertex vertex(float x, float y, float z, float u, float v) {
    Vertex out;
    out.position = {x, y, z};
    out.normal = {0, -1, 0};
    out.uv = {u, v};
    return out;
}

Picture checks(std::uint32_t width, std::uint32_t height) {
    Picture out{width, height, {}};
    for (std::uint32_t y = 0; y < height; y++) {
        for (std::uint32_t x = 0; x < width; x++) {
            const bool lit = (x / 4 + y / 4) % 2;
            const std::array<std::uint8_t, 4> pixel = {static_cast<std::uint8_t>(lit ? 200 : 40), static_cast<std::uint8_t>(x % 8 * 20),
                                                       90, static_cast<std::uint8_t>(y < 4 ? 0 : 255)};
            out.rgba.insert(out.rgba.end(), pixel.begin(), pixel.end());
        }
    }
    return out;
}

void strips() {
    constexpr std::uint32_t kSide = 12;
    std::vector<std::uint32_t> grid;
    std::multiset<std::array<std::uint32_t, 3>> wanted, got;
    const auto sorted = [](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        std::array<std::uint32_t, 3> t = {a, b, c};
        std::sort(t.begin(), t.end());
        return t;
    };
    for (std::uint32_t y = 0; y + 1 < kSide; y++) {
        for (std::uint32_t x = 0; x + 1 < kSide; x++) {
            const std::uint32_t a = y * kSide + x, b = a + 1, c = a + kSide, d = c + 1;
            grid.insert(grid.end(), {a, b, c, b, d, c});
            wanted.insert({sorted(a, b, c), sorted(b, d, c)});
        }
    }
    grid.insert(grid.end(), {3, 3, 4});
    bool short_enough = true;
    const std::vector<Strip> made = make_strips(grid, 30);
    for (const Strip &strip : made) {
        short_enough = short_enough && strip.size() >= 3 && strip.size() <= 30;
        for (std::size_t i = 2; i < strip.size(); i++) {
            got.insert(sorted(strip[i - 2], strip[i - 1], strip[i]));
        }
    }
    check("strips: every triangle once, none of no size", got == wanted);
    check("strips: none too long, and few of them", short_enough && made.size() < wanted.size() / 4);
}

void model_and_textures() {
    const Picture large = checks(64, 32), odd = checks(100, 70);
    const std::array<PackRequest, 3> requests = {{{&large, TextureUse::rooms}, {&odd, TextureUse::rooms}, {&large, TextureUse::late_rooms}}};
    const auto pack = pack_textures(requests, nullptr);
    Vertex far = vertex(100, 0, 100, 1e30F, 0);
    const std::array<Vertex, 3> endless = {vertex(0, 0, 0, 0, 0), vertex(100, 0, 0, 0, 0), far};
    const std::array<std::uint32_t, 3> one = {0, 1, 2};
    const std::array<ModelSurface, 1> too_much = {{{1, Blending::none, endless, one}}};
    check("a texture that repeats without end is refused", !write_model(too_much, kRoomEdge_cm));
    check("the textures fit", pack && pack->halvings == 0);
    const std::array<Vertex, 4> floor = {vertex(-100, 0, -100, 0, 0), vertex(100, 0, -100, 1, 0), vertex(100, 0, 100, 1, 1), vertex(-100, 0, 100, 0, 1)};
    // a floor of 90 m whose texture repeats 30 times
    const std::array<Vertex, 4> wide = {vertex(-4500, 0, -4500, 0, 0), vertex(4500, 0, -4500, 30, 0), vertex(4500, 0, 4500, 30, 30), vertex(-4500, 0, 4500, 0, 30)};
    const std::array<std::uint32_t, 6> two = {0, 1, 2, 0, 2, 3};
    const std::array<ModelSurface, 3> surfaces = {{{pack->tex0[0], Blending::none, floor, two},
                                                   {pack->tex0[1], Blending::none, wide, two},
                                                   {pack->tex0[2], Blending::added, floor, two}}};
    MapContents contents;
    contents.room_models = {*write_model(surfaces, kFarEdge_cm)};
    contents.texture_packets = pack->packets;
    const auto map = one_room(contents);
    const Models models = map_models(*map, {});
    check("one model, three surfaces", models.models.size() == 1 && models.models[0].surfaces.size() == 3);
    const std::vector<Surface> &read = models.models[0].surfaces;
    check("the floor's triangles", triangles_of(read[0]) == Triangles{triangle({-100, 0, -100}, {100, 0, -100}, {100, 0, 100}),
                                                                       triangle({-100, 0, -100}, {100, 0, 100}, {-100, 0, 100})});
    check("the wide one is cut up, with no part lost", read[1].triangles.size() > 60 &&
                                                          std::abs(area(triangles_of(read[1])) - 9000.0 * 9000.0) < 1.0);
    const bool sayable = std::all_of(read[1].vertices.begin(), read[1].vertices.end(), [](const Vertex &v) {
        const float want_u = (v.position[0] + 4500) / 300, want_v = (v.position[2] + 4500) / 300;
        const auto off = [](float a, float b) { return std::abs((a - b) - std::round(a - b)); };
        return std::abs(v.uv[0]) < 8 && std::abs(v.uv[1]) < 8 && off(v.uv[0], want_u) < 0.01F && off(v.uv[1], want_v) < 0.01F;
    });
    check("  and its texture lies as it did", sayable);
    check("added light stays so", read[2].blending == Blending::added);
    const Picture &back = models.pictures[static_cast<std::size_t>(read[0].picture)];
    int worst = 0;
    for (std::size_t i = 0; i < large.rgba.size() && back.rgba.size() == large.rgba.size(); i++) {
        if (large.rgba[i | 3] != 0) {
            worst = std::max(worst, std::abs(back.rgba[i] - large.rgba[i]));
        }
    }
    check("the picture comes back", back.width == 64 && back.height == 32 && worst <= 1);
    check("  clear where it was", back.rgba[3] == 0 && back.rgba[back.rgba.size() - 1] == 255);
    const Picture &scaled = models.pictures[static_cast<std::size_t>(read[1].picture)];
    check("an odd size goes to the next power of two", scaled.width == 128 && scaled.height == 128);
}

void many_textures() {
    const Picture big = checks(512, 512);
    const std::vector<PackRequest> many(12, {&big, TextureUse::rooms});
    const auto pack = pack_textures(many, nullptr);
    check("too much texture: the largest are halved", pack && pack->halvings > 0);
    std::string error;
    check("too many pictures: refused", !pack_textures(std::vector<PackRequest>(81, {&big, TextureUse::rooms}), &error) && !error.empty());
}

CollisionTriangle flat(float x, float z, float y, float size) {
    return {{{{x, y, z}, {x + size, y, z + size}, {x + size, y, z}}}, CollisionList::floor, 0};
}

void collision() {
    std::vector<CollisionTriangle> field;
    for (int x = 0; x < 60; x++) {
        for (int z = 0; z < 60; z++) {
            CollisionTriangle t = flat(static_cast<float>(x) * 100, static_cast<float>(z) * 100, 0, 100);
            t.kind = static_cast<std::uint8_t>(x % 3);
            t.list = z % 2 ? CollisionList::floor : CollisionList::water;
            field.push_back(t);
        }
    }
    MapContents contents;
    contents.room_collision = write_collision(field);
    bool small = true;
    for (const Blob &mesh : contents.room_collision) {
        small = small && get32(mesh, 0x0C) <= kCollisionPoints;
    }
    check("a large field is several meshes", contents.room_collision.size() > 4 && small);
    const std::size_t meshes = contents.room_collision.size();
    contents.rooms.assign(meshes * 0x80, 0); // (the reader takes as many meshes as the rooms name)
    for (std::size_t i = 0; i < meshes; i++) {
        put16(contents.rooms, i * 0x80 + 0x32, static_cast<std::uint16_t>(i));
    }
    contents.script.resize(16);
    contents.sound_bank.resize(16);
    Triangles floors, water;
    for (const Model &model : map_models(*MapFile::read(contents.write(), nullptr), {}).models) {
        for (const Surface &surface : model.surfaces) {
            (surface.name == "floor" ? floors : water).merge(triangles_of(surface));
        }
    }
    check("  with every triangle in its list", floors.size() == 1800 && water.size() == 1800);
    check("a single triangle has the points the game needs", get32(write_collision(std::span(field).first(1))[0], 0x0C) == 4);
}

// Two steps up from a floor, between two walls; a ceiling
void sorting() {
    using Vec3 = std::array<float, 3>;
    std::vector<CollisionTriangle> all;
    const auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
        all.push_back({{a, c, b}, CollisionList::floor, 0}); // (its front is up for a floor, y down)
        all.push_back({{a, d, c}, CollisionList::floor, 0});
    };
    quad({0, 0, 0}, {0, 0, 100}, {100, 0, 100}, {100, 0, 0});            // the floor
    quad({0, 0, 100}, {0, -40, 100}, {100, -40, 100}, {100, 0, 100});    // a riser
    quad({0, -40, 100}, {0, -40, 200}, {100, -40, 200}, {100, -40, 100}); // a step
    quad({0, -40, 200}, {0, -140, 200}, {100, -140, 200}, {100, -40, 200}); // too high to step up
    quad({0, -140, 200}, {0, -140, 300}, {100, -140, 300}, {100, -140, 200});
    quad({0, 0, 0}, {0, -300, 0}, {0, -300, 100}, {0, 0, 100});          // a wall
    quad({0, -300, 0}, {100, -300, 0}, {100, -300, 100}, {0, -300, 100}); // the ceiling
    sort_collision(all);
    using enum CollisionList;
    const std::array<CollisionList, 7> wanted = {floor, floor, floor, wall, floor, wall, second_wall};
    bool right = true;
    for (std::size_t i = 0; i < all.size(); i++) {
        right = right && all[i].list == wanted[i / 2];
    }
    check("floors, a step, what is too high, a wall and a ceiling are told apart", right);
}

// ---- The game's own maps ----------------------------------------------------------------------------------------------
Blob file_bytes(const char *name) {
    std::ifstream in(name, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

bool same_collision(const Model &model) {
    std::vector<CollisionTriangle> all;
    const std::map<std::string, CollisionList> lists = {
        {"wall", CollisionList::wall}, {"floor", CollisionList::floor}, {"second_wall", CollisionList::second_wall},
        {"barrier", CollisionList::barrier}, {"hazard", CollisionList::hazard}, {"water", CollisionList::water}};
    for (const Surface &surface : model.surfaces) {
        for (std::size_t i = 0; i + 2 < surface.triangles.size(); i += 3) {
            const auto at = [&](std::size_t k) { return surface.vertices[surface.triangles[i + k]].position; };
            all.push_back({{at(0), at(1), at(2)}, lists.at(surface.name), 0});
        }
    }
    MapContents contents;
    contents.room_collision = write_collision(all);
    contents.rooms.assign(contents.room_collision.size() * 0x80, 0);
    for (std::size_t i = 0; i < contents.room_collision.size(); i++) {
        put16(contents.rooms, i * 0x80 + 0x32, static_cast<std::uint16_t>(i));
    }
    contents.script.resize(16);
    contents.sound_bank.resize(16);
    double wanted = area(all_triangles(model)), got = 0;
    for (const Model &made : map_models(*MapFile::read(contents.write(), nullptr), {}).models) {
        got += area(all_triangles(made));
    }
    return std::abs(wanted - got) <= wanted * 1e-6;
}

bool same_model(const Model &model) {
    std::vector<ModelSurface> surfaces;
    for (const Surface &surface : model.surfaces) {
        surfaces.push_back({1, surface.blending, surface.vertices, surface.triangles});
    }
    MapContents contents;
    contents.room_models = {*write_model(surfaces, kFarEdge_cm)};
    contents.rooms.resize(0x80);
    contents.script.resize(16);
    contents.sound_bank.resize(16);
    const Models made = map_models(*MapFile::read(contents.write(), nullptr), {});
    const double wanted = area(all_triangles(model));
    // (a triangle that is cut up has its new corners put on whole centimetres: much, for one of a few centimetres)
    constexpr double kRounding = 100;
    return made.models.size() == 1 && std::abs(wanted - area(all_triangles(made.models[0]))) <= wanted * 0.002 + kRounding;
}

int game_maps(int count, char **names) {
    for (int i = 0; i < count; i++) {
        const Blob file = file_bytes(names[i]);
        std::string error;
        const auto contents = MapContents::read(file, &error);
        check(std::string(names[i]) + " written the same", contents && contents->write() == file);
        const auto map = MapFile::read(file, &error);
        if (!contents || !map) {
            std::printf("     %s\n", error.c_str());
            continue;
        }
        int wrong = 0;
        for (const Model &model : map_models(*map, std::vector<bool>(map->count(ListId::objects))).models) {
            if (model.name.starts_with("room_collision_") ? !same_collision(model) : model.name.starts_with("room_") && !same_model(model)) {
                std::printf("     %s differs\n", model.name.c_str());
                wrong++;
            }
        }
        check("  its rooms made again", wrong == 0);
    }
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}

} // namespace

int main(int argc, char **argv) {
    if (argc > 2 && std::string_view(argv[1]) == "--maps") {
        return game_maps(argc - 2, argv + 2);
    }
    strips();
    model_and_textures();
    many_textures();
    collision();
    sorting();
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}
