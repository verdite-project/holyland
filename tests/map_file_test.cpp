// A map's file taken apart and put together again (port/map_file/map_file.hpp), on a small made-up map.
//
//   map_file_test                  the tests
//   map_file_test --maps FILE...   the game's own maps (NNN.map files): read and written, the same byte for byte
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>

#include "made_up_map.hpp"
#include "map_file.hpp"

namespace {

using port::map::ListId;
using port::map::MapFile;
using Bytes = std::vector<std::uint8_t>;

int failed, checked;

void check(const char *what, bool ok) {
    checked++;
    if (!ok) {
        failed++;
    }
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

double get(const MapFile &map, ListId list, std::size_t index, std::string_view field, std::size_t axis = 0) {
    return port::map::field_get(map.record(list, index), *port::map::field_named(list, field), axis);
}

void unchanged() {
    const Bytes file = made_up::map();
    std::string error;
    const auto map = MapFile::read(file, &error);
    check("the made-up map reads", map.has_value());
    if (!map) {
        std::printf("     %s\n", error.c_str());
        return;
    }
    check("written the same", map->write() == file);
    check("its counts", map->count(ListId::rooms) == 3 && map->count(ListId::objects) == 4 &&
                            map->count(ListId::enemies) == 2 && map->count(ListId::items) == 2);
    check("a field", get(*map, ListId::objects, 2, "position", 1) == 201.0);
}

void additions() {
    const Bytes file = made_up::map();
    auto map = MapFile::read(file, nullptr);
    const std::size_t object = map->add_copy(ListId::objects, 1);
    const std::size_t enemy = map->add_copy(ListId::enemies, 0);
    const std::size_t item = map->add_copy(ListId::items, 1);
    check("added at the end", object == 4 && enemy == 2 && item == 2);
    const Bytes out = map->write();
    const std::size_t moved = 0x80 + 0x60 + 0x40;
    check("the file grew by them", out.size() == file.size() + moved);

    bool parts = true;
    for (std::size_t i = 0; i < made_up::kPartCount; i++) {
        const std::size_t at = made_up::get32(out, made_up::kOffsetsAt[i]);
        parts = parts && at == made_up::kPartsAt + i * made_up::kPartSize + moved &&
                made_up::get32(out, at) == 0xABCD0000u + i;
    }
    check("every part is where the header says", parts);
    check("a part that is not there stays so", made_up::get32(out, 0x10) == 0);
    const std::size_t sound = made_up::get32(out, 0x28);
    check("the sound bank's offsets follow", made_up::get32(out, sound + 0x04) == sound + 0x20 &&
                                                 made_up::get32(out, sound + 0x08) == 0x10 &&
                                                 made_up::get32(out, sound + 0x0C) == sound + 0x30);

    const auto again = MapFile::read(out, nullptr);
    check("it reads again", again && again->count(ListId::objects) == 5 && again->write() == out);
    check("the copy is the original's", again && get(*again, ListId::objects, 4, "position", 0) == 100.0);
    check("the others keep their numbers", again && get(*again, ListId::objects, 3, "position", 0) == 300.0);
    check("how many there were is kept", again && again->original_count(ListId::objects) == 4);
}

void fields() {
    auto map = MapFile::read(made_up::map(), nullptr);
    const auto set = [&](ListId list, std::string_view field, double value) {
        return port::map::field_set(map->record(list, 0), *port::map::field_named(list, field), 0, value);
    };
    check("a whole number set", set(ListId::objects, "use_script", 700) && get(*map, ListId::objects, 0, "use_script") == 700);
    check("a negative one", set(ListId::objects, "params", -5) && get(*map, ListId::objects, 0, "params") == -5);
    check("some bits set", set(ListId::enemies, "start", 2) && set(ListId::enemies, "item", 0xFFFF) &&
                               get(*map, ListId::enemies, 0, "start") == 2 && get(*map, ListId::enemies, 0, "item") == 0xFFFF &&
                               get(*map, ListId::enemies, 0, "drops_item") == 0);
    check("too large is refused", !set(ListId::objects, "use_script", 70000) && !set(ListId::enemies, "start", 4) &&
                                      !set(ListId::objects, "position", 1e300));
    check("not whole is refused", !set(ListId::objects, "use_script", 1.5));
    check("not a number is refused", !set(ListId::objects, "position", std::numeric_limits<double>::quiet_NaN()));
    check("a refused value changes nothing", get(*map, ListId::objects, 0, "use_script") == 700);
}

void broken() {
    const Bytes file = made_up::map();
    std::string error;
    bool refused = true;
    for (std::size_t size = 0; size < file.size(); size += 16) {
        refused = refused && !MapFile::read(std::span(file).first(size), &error);
    }
    check("cut short anywhere: refused", refused);
    for (const std::size_t at : {0x00u, 0x04u, 0x28u, 0x3Cu, 0x3Eu, 0x40u, 0x42u, 0x44u}) {
        Bytes bad = file;
        made_up::put16(bad, at, 0xFFFF);
        made_up::put16(bad, at + 2, 0xFFFF);
        refused = refused && !MapFile::read(bad, &error);
    }
    check("counts and offsets past the end: refused", refused);
}

int game_maps(int count, char **names) {
    std::size_t most = 0;
    for (int i = 0; i < count; i++) {
        std::ifstream in(names[i], std::ios::binary);
        const Bytes file{std::istreambuf_iterator<char>(in), {}};
        std::string error;
        const auto map = MapFile::read(file, &error);
        check(names[i], map && map->write() == file && map->work_bytes() < MapFile::kWorkRoom);
        if (map) {
            most = std::max(most, map->work_bytes());
        } else {
            std::printf("     %s\n", error.c_str());
        }
    }
    std::printf("the most working memory: %zu of %zu\n", most, MapFile::kWorkRoom);
    return failed != 0;
}

} // namespace

int main(int argc, char **argv) {
    if (argc > 2 && std::string_view(argv[1]) == "--maps") {
        return game_maps(argc - 2, argv + 2);
    }
    unchanged();
    additions();
    fields();
    broken();
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}
