// Maps of mods' own (port/map_file/custom_map.h), with the files they are made of: map.glb (gltf_read.hpp), its PNGs
// (png_read.hpp), map.json. The "disc" is made up here: no game data.
#include "custom_map.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <string_view>

#include "asset_import.hpp"
#include "gltf_read.hpp"
#include "little_endian.hpp"
#include "map_changes.h"
#include "map_contents.hpp"
#include "map_export.hpp"
#include "map_models.hpp"
#include "model_write.hpp"
#include "png_read.hpp"

namespace {

using namespace port::map;

int failed, checked;

void check(const std::string &what, bool ok) {
    checked++;
    failed += ok ? 0 : 1;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
}

// ---- The made-up disc: map 99 with two rooms and a box on the floor, map 98 with an item lying about ----------------
constexpr int kBox = 1, kBorrower = 2, kHerb = 3, kHerbModel = 7;

Surface square(float size, float x, float z) {
    Surface out;
    for (const auto &[dx, dz] : {std::pair{0.0F, 0.0F}, std::pair{size, 0.0F}, std::pair{size, size}, std::pair{0.0F, size}}) {
        Vertex vertex;
        vertex.position = {x + dx, 0, z + dz};
        vertex.normal = {0, -1, 0};
        vertex.uv = {dx / 200, dz / 200};
        out.vertices.push_back(vertex);
    }
    out.triangles = {0, 1, 2, 0, 2, 3}; // (its front is up)
    return out;
}

TexturedModel prop(std::uint64_t tex0) {
    const Surface surface = square(50, 0, 0);
    const std::array<ModelSurface, 1> surfaces = {{{tex0, Blending::none, surface.vertices, surface.triangles}}};
    Blob no_textures(16);
    no_textures[0] = 16;
    return {*write_model(surfaces, kRoomEdge_cm), no_textures};
}

void put_record(Blob &list, std::size_t size, std::initializer_list<std::pair<std::size_t, std::uint16_t>> fields) {
    const std::size_t at = list.size();
    list.resize(at + size);
    for (const auto &[field, value] : fields) {
        put16(list, at + field, value);
    }
}

MapContents disc_map() {
    MapContents out;
    out.rooms.resize(2 * 0x80);
    out.rooms[0x3A] = out.rooms[0x80 + 0x3A] = 0xFF; // no links
    out.rooms[0x80 + 0x38] = 1;                      // the second room's bit
    out.flag_blocks.resize(2 * 0x40);
    out.flag_blocks[0x40] = 3; // from the second room both are seen
    out.script = {0xFE, 0x7F, 0x90, 1, 0, 0, 0x91, 1, 0, 0, 0, 0, 0, 0, 0, 0};
    out.sound_bank.assign(32, 0x5A);
    put32(out.sound_bank, 4, 16);
    put32(out.sound_bank, 12, 16);
    return out;
}

Blob disc_file(std::string_view name) {
    if (name == "param/obj.prm") {
        Blob kinds(0x80 * 4);
        for (std::size_t kind = 0; kind < 4; kind++) {
            put16(kinds, kind * 0x80 + 4, 0);
            put16(kinds, kind * 0x80 + 6, 0xFFFF);
        }
        kinds[kBox * 0x80] = 4; // a chest
        return kinds;
    }
    if (name == "param/item_nam.prm") {
        Blob items(0x40 * 8);
        put16(items, kHerb * 0x40 + 0x30, kHerbModel);
        return items;
    }
    MapContents map = disc_map();
    if (name == "099.map") {
        put_record(map.objects, 0x80, {{0x30, kBox}, {0x32, 0}, {0x34, 0xFFFF}, {0x36, 0xFFFF}, {0x3A, 9}, {0x40, 55}});
        put_record(map.objects, 0x80, {{0x30, kBorrower}, {0x32, 1}, {0x34, 0xFFFF}, {0x36, 0xFFFF}});
        map.plain_models = {prop(0), prop(0x2E40)}; // the second's texture is its map's
        put_record(map.enemies, 0x60, {{0x30, 4}, {0x4E, 77}});
        return map.write();
    }
    if (name == "098.map") {
        put16(map.item_tables, 0, kHerbModel);
        map.item_models = {prop(0)};
        return map.write();
    }
    return {};
}

unsigned char *read_disc(const char *name, std::uint32_t *size) {
    const Blob file = disc_file(name);
    auto *out = file.empty() ? nullptr : static_cast<unsigned char *>(std::malloc(file.size()));
    if (out != nullptr) {
        std::memcpy(out, file.data(), file.size());
        *size = static_cast<std::uint32_t>(file.size());
    }
    return out;
}

int add_message(const char *text) {
    return std::string_view(text) == "Hello" ? 8000 : 0;
}

int item_number(const char *name) {
    return std::string_view(name) == "a-mod/herb" ? kHerb : -1;
}

int creature_number(const char *name) {
    return std::string_view(name) == "a-mod/lord" ? 256 : -1;
}

std::vector<std::string> told_behaviours; // "<mod> <map> <object> <script>", by the last build

void tell_behaviour(const char *mod, int map, int object, const char *script) {
    told_behaviours.push_back(std::string(mod) + " " + std::to_string(map) + " " + std::to_string(object) + " " + script);
}

const MapGame kGame = {read_disc, item_number, add_message, creature_number, tell_behaviour};

// ---- A map.glb --------------------------------------------------------------------------------------------------------
Blob two_rooms() {
    Picture picture{16, 16, {}};
    for (int i = 0; i < 256; i++) {
        picture.rgba.insert(picture.rgba.end(), {static_cast<std::uint8_t>(i), 100, 50, 255});
    }
    Surface hall = square(1000, -500, -500), yard = square(1000, -500, 500);
    hall.picture = yard.picture = 0;
    return export_glb({{picture}, {{"Hall", {hall}}, {"Yard", {yard}}}});
}

struct Made {
    std::optional<MapFile> map;
    std::optional<MapContents> parts;
    std::string problem;
};

Made build(const std::string &json, const Blob &glb, int number = 50) {
    const CustomMap source = {number, json.data(), json.size(), glb.data(), glb.size(), "a-mod"};
    std::size_t size = 0;
    std::array<char, 300> problem{};
    told_behaviours.clear();
    const std::unique_ptr<unsigned char, decltype(&std::free)> file(
        custom_map_build(&source, &kGame, &size, problem.data(), problem.size()), &std::free);
    Made out{std::nullopt, std::nullopt, problem.data()};
    if (file) {
        out.map = MapFile::read({file.get(), size}, nullptr);
        out.parts = MapContents::read({file.get(), size}, nullptr);
    }
    return out;
}

double get(const Made &made, ListId list, std::size_t index, std::string_view name, std::size_t which = 0) {
    return field_get(made.map->record(list, index), *field_named(list, name), which);
}

bool refused(const std::string &json, std::string_view about) {
    const Made made = build(json, two_rooms());
    const bool right = !made.map && made.problem.find(about) != std::string::npos;
    if (!right) {
        std::printf("     said: %s\n", made.problem.c_str());
    }
    return right;
}

void least() {
    const Made made = build(R"({"format": 1})", two_rooms());
    check("the least a map can be: " + made.problem, made.map && made.parts);
    if (!made.map) {
        return;
    }
    check("two rooms where they were", made.map->count(ListId::rooms) == 2 && get(made, ListId::rooms, 0, "position", 2) == 0 &&
                                           get(made, ListId::rooms, 1, "position", 2) == 1000);
    const Models models = map_models(*made.map, {});
    std::size_t floors = 0;
    for (const Model &model : models.models) {
        for (const Surface &surface : model.surfaces) {
            floors += surface.name == "floor" ? surface.triangles.size() / 3 : 0;
        }
    }
    check("with floors to stand on", floors == 4);
    check("the sounds are the disc's", made.parts->sound_bank == disc_map().sound_bank);
    check("every room is drawn from every room", made.parts->flag_blocks.size() == 0x40 && made.parts->flag_blocks[0] == 1 &&
                                                     made.parts->rooms[0x38] == 0 && made.parts->rooms[0x80 + 0x38] == 0);
}

void all_there_is() {
    const Made made = build(R"({"format": 1, "title": "Two Rooms",
        "settings": {"start_position": [1, 2, 3], "start_heading": 1.5},
        "fogs": [{"color": [1, 2, 3], "near": 100, "far": 1100}], "lights": [{"ambient": [0.5, 0.25, 0.125]}],
        "rooms": {"Yard": {"link": 1, "waits": true, "id": 12, "light": 3}, "Hall": {"kind": "late"}},
        "links": [{"map": 51, "position": [0, 0, 1500]}, {"map": 99, "position": [0, 10, -500], "their_room": 1}],
        "objects": [{"copy_of": [99, 0], "position": [5, 6, 7], "id": 2, "use_script": 1}, {"copy_of": [99, 0], "behaviour": "scripts/gate.gd"}],
        "enemies": [{"copy_of": [99, 0], "position": [8, 9, 10]}], "items": [{"item": 3, "position": [11, 12, 13]}],
        "script": "script 1\nwait 1\nend\n"})", two_rooms());
    check("a map with everything: " + made.problem, made.map && made.parts);
    if (!made.map) {
        return;
    }
    const Blob &links = made.parts->links, &blocks = made.parts->flag_blocks;
    check("where it starts", get(made, ListId::map, 0, "start_position", 2) == 3);
    check("its fog: all of it at the far end", std::abs(get_float(made.parts->settings, 8) + get_float(made.parts->settings, 12) / 1100) < 0.01F &&
                                                  std::abs(get_float(made.parts->settings, 8) + get_float(made.parts->settings, 12) / 100 - 255) < 0.01F);
    check("its light", get(made, ListId::lights, 0, "ambient", 1) == 0.25 && get(made, ListId::lights, 1, "ambient", 1) != 0.25);
    check("links, as the game has them", get_float(links, 8) == -1500 && get16(links, 12) == 51 && get_float(links, 16 + 4) == -10 && get16(links, 28) == 99);
    check("the room they begin in", made.parts->rooms[0x80 + 0x3A] == 1 && made.parts->rooms[0x80 + 0x39] == 1 && made.parts->rooms[0x3A] == 0xFF);
    check("rooms of the other maps are seen", blocks[0x20] == 51 && blocks[0x30] == 0 && blocks[0x21] == 99 && blocks[0x31] == 1 && blocks[0x22] == 99 && blocks[0x32] == 0);
    check("an object, with its model once", made.parts->plain_models.size() == 1 && made.map->count(ListId::objects) == 2 &&
                                                get(made, ListId::objects, 0, "position", 1) == 6);
    check("its script and id, not the disc's", get(made, ListId::objects, 0, "use_script") == 1 && get(made, ListId::objects, 0, "id") == 2 &&
                                                  get(made, ListId::objects, 1, "use_script") == 0 && get(made, ListId::objects, 1, "id") == 0);
    check("an object's behaviour is told", told_behaviours == std::vector<std::string>{"a-mod 50 1 scripts/gate.gd"});
    check("an enemy", get(made, ListId::enemies, 0, "kind") == 4 && get(made, ListId::enemies, 0, "talk_script") == 0);
    check("an item, with a model from another map", made.parts->item_models.size() == 1 && get16(made.parts->item_tables, 0) == kHerbModel &&
                                                       get(made, ListId::items, 0, "item") == kHerb);
    std::array<char, 20> title{};
    const std::string json = R"({"title": "Two Rooms"})";
    check("its title", custom_map_title(json.data(), json.size(), title.data(), title.size()) && std::string_view(title.data()) == "Two Rooms");
}

void items_by_name() {
    const Made made = build(R"({"format": 1, "items": [{"item": "a-mod/herb", "position": [1, 2, 3]}],
        "enemies": [{"copy_of": [99, 0], "item": "a-mod/herb"}, {"copy_of": [99, 0], "kind": "a-mod/lord"}], "script": "script 1\nadd_item a-mod/herb 1\nend\n"})", two_rooms());
    check("items by name: " + made.problem, made.map && made.parts);
    if (!made.map) {
        return;
    }
    check("one lying about is the number the name has", get(made, ListId::items, 0, "item") == kHerb && made.parts->item_models.size() == 1);
    check("and one an enemy drops", get(made, ListId::enemies, 0, "item") == kHerb);
    check("an enemy of a mod's kind is that kind's number", get(made, ListId::enemies, 1, "kind") == 256);
}

void refusals() {
    check("no JSON, another format", refused("{", "not valid JSON") && refused(R"({"format": 2})", "another Holyland"));
    check("a room that is not there", refused(R"({"format": 1, "rooms": {"Hal": {}}})", "no room \"Hal\""));
    check("a kind that is not known", refused(R"({"format": 1, "rooms": {"Hall": {"kind": "roof"}}})", "room \"Hall\""));
    check("a link that is not there", refused(R"({"format": 1, "rooms": {"Hall": {"link": 0}}})", "\"link\""));
    check("a link to itself, to nowhere", refused(R"({"format": 1, "links": [{"map": 50}]})", "no other map") &&
                                              refused(R"({"format": 1, "links": [{"map": 97, "their_room": 0}]})", "map 97"));
    check("an object that is not there", refused(R"({"format": 1, "objects": [{"copy_of": [99, 7]}]})", "objects 7") &&
                                             refused(R"({"format": 1, "objects": [{"copy_of": 7}]})", "copy_of"));
    check("an object's behaviour out of the mod's folder", refused(R"({"format": 1, "objects": [{"copy_of": [99, 0], "behaviour": "../x.gd"}]})", "behaviour"));
    check("  told for none", told_behaviours.empty());
    check("an object with its map's textures", refused(R"({"format": 1, "objects": [{"copy_of": [99, 1]}]})", "its map's textures"));
    check("an item of a mod that is not on", refused(R"({"format": 1, "items": [{"item": "b-mod/herb"}]})", "\"b-mod/herb\"") &&
                                                 refused(R"({"format": 1, "script": "script 1\nadd_item b-mod/herb 1\nend"})", "b-mod/herb"));
    check("a kind of a mod that is not on",
          refused(R"({"format": 1, "enemies": [{"copy_of": [99, 0], "kind": "b-mod/lord"}]})", "\"b-mod/lord\""));
    check("an item no map has", refused(R"({"format": 1, "items": [{"item": 5}]})", "no map of the disc"));
    check("a script with a mistake", refused(R"({"format": 1, "script": "script 1\nfly\nend"})", "line 2"));
    check("a fog inside out", refused(R"({"format": 1, "fogs": [{"near": 5, "far": 5}]})", "fog"));
    check("too many lights", refused(R"({"format": 1, "lights": [)" + [] {
              std::string many = "{}";
              for (int i = 0; i < 32; i++) { many += ", {}"; }
              return many; }() + "]}", "lights"));
}

void the_way_back() {
    const std::string json = R"({"format": 1, "links": [{"map": 99, "position": [0, 10, -500], "their_room": 1}]})";
    const CustomMap source = {50, json.data(), json.size(), nullptr, 0, "a-mod"};
    const Blob file = disc_file("099.map");
    std::array<int, CUSTOM_MAP_LINKS> maps{};
    check("which maps lead back", custom_map_links_back(&source, maps.data()) == 1 && maps[0] == 99);
    std::size_t size = 0;
    std::array<char, 300> problem{};
    const auto back = [&](const Blob &from) {
        const std::unique_ptr<unsigned char, decltype(&std::free)> made(
            custom_map_link_back(&source, 99, from.data(), from.size(), &size, problem.data(), problem.size()), &std::free);
        return made ? Blob(made.get(), made.get() + size) : Blob();
    };
    const Blob linked = back(file);
    const auto parts = MapContents::read(linked, nullptr);
    check("the way back", parts && parts->rooms[0x80 + 0x3A] == 31 && get16(parts->links, 31 * 16 + 12) == 50 &&
                              get_float(parts->links, 31 * 16 + 8) == -500);
    const Blob before = MapContents::read(file, nullptr)->flag_blocks;
    check("the new map is seen from there", parts && std::count(parts->flag_blocks.begin() + 0x60, parts->flag_blocks.begin() + 0x70, 50) == 1 &&
                                                parts->flag_blocks.size() == before.size());
    check("a room has one way out", back(linked).empty() && std::string_view(problem.data()).find("already") != std::string_view::npos);
}

// ---- A disc's map changed with another's objects (map_changes.h) ------------------------------------------------------
std::optional<MapContents> changed(const char *name, const std::string &added, std::size_t *own_objects) {
    const Blob file = disc_file(name);
    const std::string json = R"({"format": 1, "made_from": ")" + map_fingerprint(file) + R"(", "added": )" + added + "}";
    MapChanges change = {"a-mod", json.data(), json.size(), 0, 0, 0};
    std::size_t size = 0;
    const std::unique_ptr<unsigned char, decltype(&std::free)> made(map_changes_apply(file.data(), file.size(), &change, 1, &kGame, &size), &std::free);
    if (!made) {
        return std::nullopt;
    }
    *own_objects = MapFile::read({made.get(), size}, nullptr)->original_count(ListId::objects);
    return MapContents::read({made.get(), size}, nullptr);
}

void changes() {
    std::size_t own = 0;
    const auto other = changed("098.map", R"({"objects": [{"copy_of": [99, 0], "position": [1, 2, 3]}, {"copy_of": [99, 0]}]})", &own);
    check("another map's object in a disc's map", other && other->plain_models.size() == 1 && other->objects.size() == 0x100);
    const auto same = changed("099.map", R"({"objects": [{"copy_of": [99, 0]}]})", &own);
    check("a model it has is used again, and its own objects are still told from those added",
          same && same->plain_models.size() == 2 && same->objects.size() == 0x180 && own == 2);
    const auto drop = changed("099.map", R"({"enemies": [{"copy_of": 0, "drops_item": 1, "item": 3}]})", &own);
    check("what an enemy drops can be seen", drop && drop->item_models.size() == 1);
    const auto held = changed("099.map", R"({"objects": [{"copy_of": 0, "params": [3, 0, 0, 0, 0, 0, 0, 0]}]})", &own);
    check("what a chest holds can be seen", held && held->item_models.size() == 1);
    check("what is not there is refused", !changed("099.map", R"({"objects": [{"copy_of": [97, 0]}]})", &own));
}

// ---- The files ---------------------------------------------------------------------------------------------------------
void files() {
    const Blob glb = two_rooms();
    const auto geometry = read_glb(glb, nullptr);
    check("a .glb reads", geometry && geometry->models.models.size() == 2 && geometry->models.pictures.size() == 1);
    const Surface &surface = geometry->models.models[1].surfaces[0], as_made = square(1000, -500, 500);
    bool same = surface.triangles == as_made.triangles;
    for (std::size_t i = 0; i < as_made.vertices.size(); i++) {
        for (std::size_t k = 0; k < 3; k++) {
            same = same && std::abs(surface.vertices[i].position[k] - as_made.vertices[i].position[k]) < 0.01F;
        }
        same = same && surface.vertices[i].uv == as_made.vertices[i].uv && surface.vertices[i].colour == as_made.vertices[i].colour;
    }
    check("  as it was written", same && geometry->models.pictures[0].rgba[17 * 4] == 17);
    // cut short or with a byte changed, anywhere: refused or read, never past its end (the sanitizers see to it)
    int read = 0;
    for (std::size_t size = 0; size < glb.size(); size += 7) {
        read += read_glb(std::span(glb).first(size), nullptr).has_value();
    }
    check("cut short: refused", read == 0);
    for (std::size_t at = 0; at < glb.size(); at += 5) {
        Blob damaged = glb;
        damaged[at] = static_cast<std::uint8_t>(damaged[at] ^ 0xFF);
        const std::string json = R"({"format": 1})";
        read += build(json, damaged).map.has_value();
    }
    check("damaged: no harm done", true);
    check("not a PNG", !read_png(Blob{1, 2, 3}, nullptr) && !read_png({}, nullptr));
}

} // namespace

int main() {
    least();
    all_there_is();
    items_by_name();
    refusals();
    the_way_back();
    changes();
    files();
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}
