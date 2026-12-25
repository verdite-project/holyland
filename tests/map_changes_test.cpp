// Mods' changes to a map (port/map_file/map_changes.h), on a small made-up map.
//
//   map_changes_test
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

#include "made_up_map.hpp"
#include "map_changes.h"
#include "map_file.hpp"
#include "port/sha256.hpp"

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

std::string made_from() {
    const Bytes file = made_up::map();
    port::Sha256Hasher hasher;
    hasher.add({reinterpret_cast<const char *>(file.data()), file.size()});
    return port::to_hex(hasher.finish());
}

std::string changes(const std::string &parts) {
    return R"({"format": 1, "map": 99, "made_from": ")" + made_from() + "\"" + (parts.empty() ? "" : ", ") + parts + "}";
}

// The objects' behaviours told by the last apply: "<mod> <map> <object> <script>"
std::vector<std::string> told_behaviours;

void tell_behaviour(const char *mod, int map, int object, const char *script) {
    told_behaviours.push_back(std::string(mod) + " " + std::to_string(map) + " " + std::to_string(object) + " " + script);
}

struct Applied {
    std::optional<MapFile> map;
    Bytes file;
    std::vector<MapChanges> changes;
};

Applied apply(const std::vector<std::string> &texts) {
    const Bytes file = made_up::map();
    Applied out;
    for (const std::string &text : texts) {
        out.changes.push_back({"a-mod", text.data(), text.size(), 0, 0, 99});
    }
    std::size_t size = 0;
    const MapGame game = {[](const char *, std::uint32_t *) -> unsigned char * { return nullptr; },
                          [](const char *name) { return std::string_view(name) == "a-mod/key" ? 381 : -1; }, nullptr,
                          [](const char *name) { return std::string_view(name) == "a-mod/lord" ? 256 : -1; }, tell_behaviour};
    told_behaviours.clear();
    unsigned char *made = map_changes_apply(file.data(), file.size(), out.changes.data(), static_cast<int>(texts.size()), &game, &size);
    if (made != nullptr) {
        out.file.assign(made, made + size);
        out.map = MapFile::read(out.file, nullptr);
        std::free(made);
    }
    return out;
}

double get(const Applied &applied, ListId list, std::size_t index, std::string_view field, std::size_t axis = 0) {
    return port::map::field_get(applied.map->record(list, index), *port::map::field_named(list, field), axis);
}

bool refused(const std::string &text) {
    const Applied applied = apply({text});
    return !applied.map && !applied.changes[0].applied;
}

// The rooms an object is drawn from are its old place's: one moved or added is drawn with the room it is in
void shown() {
    const double before = port::map::field_get(MapFile::read(made_up::map(), nullptr)->record(ListId::objects, 2),
                                               *port::map::field_named(ListId::objects, "shown_from"));
    const Applied moved = apply({changes(R"("changed": {"objects": {"2": {"position": [1, 2, 3]}}},
                                           "added": {"objects": [{"copy_of": 2, "position": [4, 5, 6]}]})")});
    check("moved and added: drawn with their own room", before != 0 && moved.map &&
                                                            get(moved, ListId::objects, 2, "shown_from") == 0 &&
                                                            get(moved, ListId::objects, 4, "shown_from") == 0);
    const Applied turned = apply({changes(R"("changed": {"objects": {"2": {"rotation": [0, 1, 0]}}})")});
    check("only turned: from the same rooms", turned.map && get(turned, ListId::objects, 2, "shown_from") == before);
}

void changing() {
    check("no changes: the same file", apply({changes("")}).file == made_up::map());
    const Applied moved = apply({changes(R"("changed": {"objects": {"2": {"position": [1.5, -2, 3], "use_script": 12}},
                                             "map": {"0": {"fog_color": [1, 2, 3]}}})")});
    check("an object moved", moved.map && get(moved, ListId::objects, 2, "position", 0) == 1.5 &&
                                 get(moved, ListId::objects, 2, "position", 1) == -2.0 &&
                                 get(moved, ListId::objects, 2, "use_script") == 12);
    check("the map's fog", moved.map && get(moved, ListId::map, 0, "fog_color", 2) == 3);
    check("the size is the same", moved.file.size() == made_up::map().size());
}

void removing() {
    const Applied gone = apply({changes(R"("removed": {"objects": [1], "enemies": [0], "items": [1]})")});
    check("the lists keep their length", gone.map && gone.map->count(ListId::objects) == 4 &&
                                             gone.map->count(ListId::enemies) == 2 && gone.map->count(ListId::items) == 2);
    check("an object starts off, far below", gone.map && get(gone, ListId::objects, 1, "starts_off") == 1 &&
                                                 get(gone, ListId::objects, 1, "position", 1) > 90000);
    check("an enemy never comes", gone.map && get(gone, ListId::enemies, 0, "start") == 2 &&
                                      get(gone, ListId::enemies, 0, "respawn_distance") == 1);
    check("an item has no chance", gone.map && get(gone, ListId::items, 1, "chance") == 0);
    check("a room cannot be removed", refused(changes(R"("removed": {"rooms": [0]})")));
}

void adding() {
    const Applied more = apply({changes(R"("added": {"objects": [{"copy_of": 1, "position": [7, 8, 9]}],
                                           "enemies": [{"copy_of": 0}, {"copy_of": 1, "talk_script": 44}]})")});
    check("added at the end", more.map && more.map->count(ListId::objects) == 5 && more.map->count(ListId::enemies) == 4);
    check("where asked", more.map && get(more, ListId::objects, 4, "position", 2) == 9);
    check("a copy has none of the scripts", more.map && get(more, ListId::objects, 4, "use_script") == 0 &&
                                                get(more, ListId::enemies, 2, "death_script") == 0);
    check("but those given", more.map && get(more, ListId::enemies, 3, "talk_script") == 44);
    const Applied lord = apply({changes(R"("added": {"enemies": [{"copy_of": 0, "kind": "a-mod/lord"}]},
                                           "changed": {"enemies": {"1": {"kind": 12}}})")});
    check("an enemy of a mod's kind, and one made another kind", lord.map && get(lord, ListId::enemies, 2, "kind") == 256 &&
                                                                   get(lord, ListId::enemies, 1, "kind") == 12);
    const auto place = [&](const Applied &from, std::size_t enemy) { return from.map->record(ListId::enemies, enemy)[0x34]; };
    check("  each loaded wherever there is room", lord.map && place(lord, 2) == 0xFF && place(lord, 1) == 0xFF);
    check("  one of the same kind where it was", more.map && place(more, 2) == place(lord, 0) && place(more, 2) != 0xFF);
    check("ids of their own", more.map && get(more, ListId::objects, 4, "id") == 0 &&
                                  get(more, ListId::enemies, 2, "id") == 255 && get(more, ListId::enemies, 3, "id") == 254);

    std::string many = "\"added\": {\"items\": [";
    for (int i = 0; i < 62; i++) {
        many += i ? ", {\"copy_of\": 0}" : "{\"copy_of\": 0}";
    }
    const Applied full = apply({changes(many + "]}")});
    check("as many items as the game has room for", full.map && full.map->count(ListId::items) == 64);
    check("one more is refused", refused(changes(many + ", {\"copy_of\": 0}]}")));
}

void several() {
    const std::string first = changes(R"("changed": {"objects": {"0": {"use_script": 1}, "1": {"use_script": 1}}},
                                         "added": {"objects": [{"copy_of": 0}]})");
    const std::string second = changes(R"("changed": {"objects": {"1": {"use_script": 2}}},
                                          "added": {"objects": [{"copy_of": 3}]})");
    const std::string third = changes(R"("changed": {"items": {"1": {"chance": 5}}})");
    const Applied all = apply({first, "{ broken", second, third});
    check("the good ones are applied", all.map && all.changes[0].applied && !all.changes[1].applied &&
                                           all.changes[2].applied && all.changes[3].applied);
    check("the later wins", all.map && get(all, ListId::objects, 0, "use_script") == 1 &&
                                get(all, ListId::objects, 1, "use_script") == 2);
    check("both add", all.map && all.map->count(ListId::objects) == 6);
    check("an overlap is told", all.changes[0].replaces == 0 && all.changes[2].replaces == 1 && all.changes[3].replaces == 0);
}

void wrong() {
    check("not JSON", refused("{ broken") && refused("") && refused("[]") && refused("3"));
    check("another format", refused(R"({"format": 2, "made_from": ")" + made_from() + "\"}"));
    check("another map's", refused(R"({"format": 1, "made_from": "00"})") && refused(R"({"format": 1})"));
    check("a record that is not there", refused(changes(R"("changed": {"objects": {"4": {}}})")) &&
                                            refused(changes(R"("changed": {"objects": {"-1": {}}})")) &&
                                            refused(changes(R"("removed": {"items": [2]})")) &&
                                            refused(changes(R"("removed": {"items": [0.5]})")) &&
                                            refused(changes(R"("added": {"items": [{"copy_of": 2}]})")) &&
                                            refused(changes(R"("added": {"items": [{}, 3]})")));
    check("a list that is not there", refused(changes(R"("changed": {"trees": {}})")));
    check("a field that is not there, or not to change", refused(changes(R"("changed": {"objects": {"0": {"size": 1}}})")) &&
                                                             refused(changes(R"("changed": {"objects": {"0": {"model": 1}}})")));
    check("a value it cannot hold", refused(changes(R"("changed": {"items": {"0": {"chance": 300}}})")) &&
                                        refused(changes(R"("changed": {"items": {"0": {"chance": "5"}}})")) &&
                                        refused(changes(R"("changed": {"items": {"0": {"position": [1, 2]}}})")) &&
                                        refused(changes(R"("changed": {"items": {"0": {"position": [1, 2, null]}}})")));
    check("the parts of another shape", refused(changes(R"("changed": {"items": {"0": 5}})")) &&
                                            !refused(changes(R"("changed": 5)")));
}

// An object's "behaviour" is no field of the map's: it is told, with the object's number, when the file is applied
void behaviours() {
    const Applied given = apply({changes(R"("changed": {"objects": {"1": {"behaviour": "scripts/lever.gd", "use_script": 3}}},
                                            "added": {"objects": [{"copy_of": 2, "behaviour": "door.gd"}]})")});
    check("a changed and an added object's behaviours are told",
          given.map && told_behaviours == std::vector<std::string>{"a-mod 99 1 scripts/lever.gd", "a-mod 99 4 door.gd"});
    check("  the rest of the change is made", given.map && get(given, ListId::objects, 1, "use_script") == 3);
    check("a behaviour not a script in the mod's folder is refused",
          refused(changes(R"("changed": {"objects": {"1": {"behaviour": "../other/x.gd"}}})")) &&
              refused(changes(R"("changed": {"objects": {"1": {"behaviour": "/x.gd"}}})")) &&
              refused(changes(R"("changed": {"objects": {"1": {"behaviour": "x.txt"}}})")) &&
              refused(changes(R"("changed": {"objects": {"1": {"behaviour": 3}}})")));
    check("only objects have one", refused(changes(R"("changed": {"items": {"0": {"behaviour": "x.gd"}}})")));
    apply({changes(R"("changed": {"objects": {"1": {"behaviour": "x.gd", "size": 1}}})")});
    check("a file left out tells none", told_behaviours.empty());
}

} // namespace

int main() {
    behaviours();
    changing();
    shown();
    removing();
    adding();
    several();
    wrong();
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}
