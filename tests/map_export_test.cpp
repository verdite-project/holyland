// The map editor's export (port/map_file/map_export.hpp) on a made-up map: a room's strip of vertices with its
// texture, the files' form, and damaged models left out rather than read past the end.
//   map_export_test                  the checks
//   map_export_test --maps FILE...   the disc's maps, each cut short in many places too (no data in the repo)
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>

#include "cJSON.h"
#include "made_up_map.hpp"
#include "map_export.hpp"
#include "map_models.hpp"

using namespace port::map;
using FileBytes = std::vector<std::uint8_t>;

namespace {

int failed, checked;

void check(const char *what, bool ok) {
    checked++;
    if (!ok) {
        failed++;
        std::printf("FAIL %s\n", what);
    }
}

bool near(float a, float b) { return std::fabs(a - b) < 0.01F; }

std::optional<MapFile> read_map(const FileBytes &file) {
    std::string error;
    return MapFile::read(file, &error);
}

constexpr std::size_t kVertices = 5, kModelSize = 0x40 + 0x90 + kVertices * 0x20;

// A one-part room model at the end of the made-up map: turned a quarter about y, moved by 100 in x, one strip of five
// vertices whose third and fourth end no triangle
FileBytes map_with_room() {
    FileBytes b = made_up::map();
    const std::size_t at = b.size(), part = at + 0x10, block = at + 0x40;
    b.resize(at + kModelSize);
    made_up::put32(b, 0x00, static_cast<std::uint32_t>(b.size()));
    made_up::put32(b, 0x04, static_cast<std::uint32_t>(at));
    made_up::put16(b, 0x2C, 1);
    made_up::put32(b, at, kModelSize);
    made_up::put16(b, at + 4, 1);
    made_up::put_float(b, part + 0x00, 100);
    made_up::put_float(b, part + 0x10, 1.5707964F);
    for (const std::size_t axis : {0x18u, 0x1Cu, 0x20u}) {
        made_up::put_float(b, part + axis, 1);
    }
    made_up::put32(b, part + 0x24, 0x40);
    made_up::put16(b, part + 0x28, 1);
    made_up::put16(b, block, (0x90 + kVertices * 0x20) / 16 - 1);
    made_up::put32(b, block + 0x40, 1U << 14 | 2U << 26 | 1U << 30); // TEX0: at block 0, 64 wide, 32 bits a pixel, 4 by 2
    made_up::put32(b, block + 0x70, 0x8000 | kVertices);
    for (std::size_t i = 0; i < kVertices; i++) {
        const std::size_t vertex = block + 0x90 + i * 0x20;
        made_up::put16(b, vertex, static_cast<unsigned>(i * 10)); // x
        made_up::put16(b, vertex + 2, 7);                         // y
        made_up::put16(b, vertex + 0x0E, i < 2 || i == 3 ? 0x8000 : 0);
        made_up::put16(b, vertex + 0x10, 4096);
        made_up::put16(b, vertex + 0x18, 128);
        made_up::put16(b, vertex + 0x1E, 64);
    }
    return b;
}

void rooms() {
    std::string error;
    const auto map = MapFile::read(map_with_room(), &error);
    check("the map reads", map.has_value());
    if (!map) {
        std::printf("     %s\n", error.c_str());
        return;
    }
    const Models models = map_models(*map, std::vector<bool>(map->count(ListId::objects)));
    check("its room is there", !models.models.empty() && models.models[0].name == "room_0" &&
                                   models.models[0].surfaces.size() == 1);
    if (models.models.empty() || models.models[0].surfaces.empty()) {
        return;
    }
    const Surface &surface = models.models[0].surfaces[0];
    check("the strip's triangles, those cut left out",
          surface.triangles == std::vector<std::uint32_t>{0, 1, 2, 2, 3, 4});
    const auto &last = surface.vertices.back();
    // a quarter turn about y takes x to -z, as the game's matrices do
    check("the part's turn and place", near(last.position[0], 100) && near(last.position[1], 7) &&
                                           near(last.position[2], -40));
    check("texture and colour", near(last.uv[0], 1) && last.colour[0] == 255 && last.colour[1] == 0 &&
                                    last.colour[3] == 127);
    check("its picture", surface.picture == 0 && models.pictures[0].width == 4 && models.pictures[0].height == 2 &&
                             models.pictures[0].rgba.size() == 32);
}

void glb() {
    const Models models = map_models(*read_map(map_with_room()), {});
    const FileBytes file = export_glb(models);
    check("a glTF file of its own length", file.size() > 28 && made_up::get32(file, 0) == 0x46546C67 &&
                                               made_up::get32(file, 8) == file.size() && file.size() % 4 == 0);
    const std::size_t size = made_up::get32(file, 12);
    const std::string text(file.begin() + 20, file.begin() + 20 + static_cast<std::ptrdiff_t>(size));
    const std::unique_ptr<cJSON, decltype(&cJSON_Delete)> json(cJSON_Parse(text.c_str()), cJSON_Delete);
    check("with its JSON", json != nullptr);
    const cJSON *nodes = cJSON_GetObjectItem(json.get(), "nodes"), *buffer = cJSON_GetArrayItem(
                                                                         cJSON_GetObjectItem(json.get(), "buffers"), 0);
    check("a node a model", cJSON_GetArraySize(nodes) == static_cast<int>(models.models.size()));
    check("and all its data", buffer && static_cast<std::size_t>(cJSON_GetObjectItem(buffer, "byteLength")->valueint) ==
                                            file.size() - 28 - size);
    bool inside = true;
    const cJSON *view;
    cJSON_ArrayForEach(view, cJSON_GetObjectItem(json.get(), "bufferViews")) {
        inside = inside && cJSON_GetObjectItem(view, "byteOffset")->valueint +
                                   cJSON_GetObjectItem(view, "byteLength")->valueint <=
                               cJSON_GetObjectItem(buffer, "byteLength")->valueint;
    }
    check("every view inside the data", inside);
}

void lists() {
    const FileBytes file = made_up::map();
    MapNames names;
    names.map = 7;
    names.title = "A \"made up\" map";
    names.enemy_kinds[3] = "Beetle";
    const std::unique_ptr<cJSON, decltype(&cJSON_Delete)> json(
        cJSON_Parse(export_json(*read_map(file), file, names).c_str()), cJSON_Delete);
    check("map.json reads back", json && cJSON_GetObjectItem(json.get(), "map")->valueint == 7 &&
                                     names.title == cJSON_GetObjectItem(json.get(), "title")->valuestring);
    const cJSON *lists = cJSON_GetObjectItem(json.get(), "lists");
    const auto count = [lists](const char *list) {
        return cJSON_GetArraySize(cJSON_GetObjectItem(cJSON_GetObjectItem(lists, list), "records"));
    };
    check("with every list", count("map") == 1 && count("rooms") == made_up::kRooms &&
                                 count("objects") == made_up::kObjects && count("enemies") == made_up::kEnemies &&
                                 count("items") == made_up::kItems && count("lights") == 32);
    check("and the fingerprint mods name", map_fingerprint(file).size() == 64 &&
                                               map_fingerprint(file) ==
                                                   cJSON_GetObjectItem(json.get(), "made_from")->valuestring);
}

// Damage to the models: never read past the end (the sanitizers' builds watch), whatever comes out
void broken() {
    const FileBytes whole = map_with_room();
    int read = 0;
    for (std::size_t at = whole.size() - kModelSize; at < whole.size(); at += 2) {
        for (const unsigned value : {0xFFFFu, 0x7FFFu, 0x0000u}) {
            FileBytes bad = whole;
            made_up::put16(bad, at, value);
            if (const auto map = read_map(bad)) {
                map_models(*map, {});
                read++;
            }
        }
    }
    check("damaged models", read > 0);
}

int game_maps(int count, char **names) {
    for (int i = 0; i < count; i++) {
        std::ifstream in(names[i], std::ios::binary);
        const FileBytes file{std::istreambuf_iterator<char>(in), {}};
        const auto map = read_map(file);
        check(names[i], map.has_value());
        if (!map) {
            continue;
        }
        for (const bool jointed : {false, true}) { // (which are, only obj.prm knows: both ways must be safe)
            map_models(*map, std::vector<bool>(map->count(ListId::objects), jointed));
        }
    }
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}

} // namespace

int main(int argc, char **argv) {
    if (argc > 2 && std::string_view(argv[1]) == "--maps") {
        return game_maps(argc - 2, argv + 2);
    }
    rooms();
    glb();
    lists();
    broken();
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}
