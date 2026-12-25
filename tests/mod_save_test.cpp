// What mods add to a save (port/include/port/mod_save.h): the section written and read, kept for mods that are not
// there, read after the mods' maps changed numbers, and damaged in every way a file can be. The mod list is made up.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "mod_section.hpp"
#include "port/content.h"
#include "port/mod_save.h"
extern "C" {
#include "port/mods.h"
#include "port/verdot.h"
}

using port::saves::ModSection;

static int failed, checked;

static void check(const char *what, bool ok) {
    checked++;
    failed += !ok;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

// ---- the mods there are now
static std::map<int, std::string> maps;        // number -> mod
static std::map<std::string, PortMod> mods;

static void add_mod(const char *id, const char *name) {
    PortMod mod{};
    std::snprintf(mod.id, sizeof(mod.id), "%s", id);
    std::snprintf(mod.name, sizeof(mod.name), "%s", name);
    mod.applied = 1;
    mods[id] = mod;
}

const char *port_mods_map_mod(int map) {
    auto found = maps.find(map);
    return found != maps.end() ? found->second.c_str() : nullptr;
}

PortMod *port_mods_by_id(const char *id) {
    auto found = mods.find(id);
    return found != mods.end() ? &found->second : nullptr;
}

static std::vector<std::string> items; // the mods', from PORT_CONTENT_DISC_ITEMS on

int port_content_item_limit(void) {
    return PORT_CONTENT_DISC_ITEMS + (int)items.size();
}

const char *port_content_item_name(int item) {
    return item >= PORT_CONTENT_DISC_ITEMS && item < port_content_item_limit()
               ? items[item - PORT_CONTENT_DISC_ITEMS].c_str()
               : nullptr;
}

int port_content_item_number(const char *name) {
    for (std::size_t i = 0; i < items.size(); i++) {
        if (items[i] == name)
            return PORT_CONTENT_DISC_ITEMS + (int)i;
    }
    return std::strchr(name, '/') == nullptr ? std::atoi(name) : -1;
}

static std::map<int, std::string> magics; // the mods', by row

int port_content_magic_limit(void) {
    return magics.empty() ? 256 : std::max(256, magics.rbegin()->first + 1);
}

const char *port_content_magic_name(int row) {
    auto found = magics.find(row);
    return found != magics.end() ? found->second.c_str() : nullptr;
}

int port_content_magic_row(const char *name) {
    for (const auto &[row, own] : magics) {
        if (own == name)
            return row;
    }
    return std::strchr(name, '/') == nullptr ? std::atoi(name) : -1;
}

// ---- the mods' scripts (port/verdot.h): their saves as the test says, and what a load gave them
static bool scripts_run;
static std::string scripts_save, scripts_loaded = "(none)";

char *port_verdot_save_json(void) {
    return scripts_run ? strdup(scripts_save.c_str()) : nullptr;
}

void port_verdot_load_json(const char *json) {
    scripts_loaded = json != nullptr ? json : "(new game)";
}

static PortModMapState state_of(int mark) {
    PortModMapState state;
    std::memset(&state, mark, sizeof(state));
    state.visited = mark != 0;
    return state;
}

static bool same(const PortModMapState &a, const PortModMapState &b) {
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}

static std::vector<std::uint8_t> section() {
    std::size_t size;
    const std::uint8_t *bytes = port_mod_section(&size);
    return {bytes, bytes + size};
}

// the game saved, with each mods' map's state being `mark`s, the player in map `in` (-1: in one of the disc's)
static std::vector<std::uint8_t> save(const std::map<int, int> &marks, int in) {
    port_mod_save_begin();
    for (auto [map, mark] : marks) {
        PortModMapState state = state_of(mark);
        port_mod_save_put_map(map, &state);
    }
    if (in >= 0) {
        PortModPlace place = {in, {1.5f, -20.25f, 12345.678f}, {0.1f, -2.5f, 0.0f}};
        port_mod_save_put_place(&place);
    }
    port_mod_save_done();
    return section();
}

static PortModSectionState load(const std::vector<std::uint8_t> &bytes) {
    PortModSectionState state = port_mod_section_offer(bytes.data(), bytes.size());
    port_mod_save_take();
    return state;
}

static bool map_is(int map, int mark) {
    PortModMapState state;
    int there = port_mod_save_get_map(map, &state);
    return there == (mark != 0) && same(state, state_of(mark));
}

static void without_mods() {
    port_mod_save_new_game();
    check("a save without mods has no section", save({}, -1).empty());
    check("a save that had none reads as nothing", load({}) == PORT_MOD_SECTION_OK && save({}, -1).empty());
    check("and its exact state is this game's", port_mod_section_same_numbers());
}

static void round_trip() {
    PortModPlace place{};

    add_mod("keep", "The Keep");
    maps = {{60, "keep"}, {5, "keep"}};
    auto bytes = save({{60, 0x5A}, {5, 0xFF}}, 60);
    check("a section is written", bytes.size() > 20);
    port_mod_save_new_game();
    check("a new game has none of it", map_is(60, 0) && !port_mod_save_get_place(&place));
    check("read back", load(bytes) == PORT_MOD_SECTION_OK && map_is(60, 0x5A) && map_is(5, 0xFF));
    check("with the player's place to the bit",
          port_mod_save_get_place(&place) && place.map == 60 && place.position[0] == 1.5f &&
              place.position[1] == -20.25f && place.position[2] == 12345.678f && place.rotation[0] == 0.1f &&
              place.rotation[1] == -2.5f);
    check("its exact state is this game's", port_mod_section_same_numbers());
    check("a save in the disc's maps has no place",
          load(save({{60, 1}, {5, 1}}, -1)) == PORT_MOD_SECTION_OK && !port_mod_save_get_place(&place));
}

static void renumbered() {
    PortModPlace place{};

    maps = {{60, "keep"}};
    auto bytes = save({{60, 7}}, 60);
    // (a map's name is its folder's today: the same mod with another map at 60 as well shows it goes by name)
    maps = {{60, "other"}, {61, "keep"}};
    add_mod("other", "Other");
    load(bytes);
    check("another mod's map of that number has none of it", map_is(60, 0) && !port_mod_save_get_place(&place));
    check("and the exact state is another game's", !port_mod_section_same_numbers());
}

static void missing_mod() {
    port_mod_save_new_game();
    maps = {{60, "keep"}, {61, "cave"}};
    add_mod("cave", "Deep Cave");
    auto bytes = save({{60, 3}, {61, 4}}, 61);
    mods.erase("cave");
    maps.erase(61);
    check("a mod that is gone is told", load(bytes) == PORT_MOD_SECTION_MISSING &&
                                            std::string(port_mod_section_missing()) == "Deep Cave");
    PortModPlace place{};
    check("the player is where the image has them", !port_mod_save_get_place(&place));
    for (int i = 0; i < 3; i++)
        load(save({{60, 10 + i}}, -1));
    check("the others go on through three saves", map_is(60, 12));
    maps.clear();
    auto kept = save({}, -1);
    check("with no mod on at all it is still kept", !kept.empty());
    maps = {{60, "keep"}, {61, "cave"}};
    add_mod("cave", "Deep Cave");
    check("back on, its things are back", load(kept) == PORT_MOD_SECTION_OK && map_is(61, 4) && map_is(60, 12));
    mods["cave"].applied = 0;
    check("one turned off is missing too", load(kept) == PORT_MOD_SECTION_MISSING);
    mods["cave"].applied = 1;
}

static void scripts_saves() {
    port_mod_save_new_game();
    check("a new game tells the scripts so", scripts_loaded == "(new game)");
    add_mod("drain", "Drain");
    maps.clear();
    scripts_run = true;
    scripts_save = R"({"drain":{"sated":true,"count":3}})";
    auto bytes = save({}, -1);
    check("the scripts' saves make a section", !bytes.empty());
    scripts_save = "";
    load(bytes);
    check("and come back to them as they were", scripts_loaded == R"({"drain":{"sated":true,"count":3}})");
    scripts_run = false;
    auto again = save({}, -1);
    load(again);
    check("a start with no scripts keeps them", scripts_loaded == R"({"drain":{"sated":true,"count":3}})");
    scripts_run = true;
    scripts_save = "";
    check("scripts that keep nothing now have no section", save({}, -1).empty());
    scripts_run = false;
}

static void unknown_kept() {
    ModSection made;
    made.set_map("keep/060", 60, state_of(9));
    auto bytes = made.bytes();
    // a newer Holyland's: the version changed
    bytes[8] = 2;
    check("a newer section is not read", load(bytes) == PORT_MOD_SECTION_UNREAD && map_is(60, 0));
    check("but written again byte for byte", save({{60, 1}}, 60) == bytes);
    check("and its exact state is not used", !port_mod_section_same_numbers());
    port_mod_save_new_game();
    check("a new game leaves it", save({}, -1).empty());
}

static PortModItemState item_of(int mark) {
    PortModItemState state{};
    state.count = (std::uint8_t)mark;
    state.shop_stock[2] = (std::uint8_t)(mark + 1);
    state.closed = mark & 1;
    for (int i = 0; i < PORT_MOD_SAVE_LEVEL; i++)
        state.level[i] = (std::uint8_t)(mark + i);
    return state;
}

static bool item_is(const char *name, int mark) {
    PortModItemState state, wanted = item_of(mark);
    return port_mod_save_get_item(port_content_item_number(name), &state) && std::memcmp(&state, &wanted, sizeof(state)) == 0;
}

// the game saved with all the items there are in it, as `mark` on, and the first in hand
static std::vector<std::uint8_t> save_items(int mark, const std::vector<PortModLyingItem> &lying) {
    port_mod_save_begin();
    for (int item = PORT_CONTENT_DISC_ITEMS; item < port_content_item_limit(); item++) {
        PortModItemState state = item_of(mark++);
        port_mod_save_put_item(item, &state);
    }
    if (!items.empty()) {
        port_mod_save_put_held(PORT_MOD_HELD_WEAPON, PORT_CONTENT_DISC_ITEMS);
        port_mod_save_put_held(PORT_MOD_HELD_AMULET, PORT_CONTENT_DISC_ITEMS);
    }
    for (const PortModLyingItem &one : lying)
        port_mod_save_put_lying(&one);
    for (const auto &[map, mod] : maps) {
        PortModMapState state = state_of(1);
        port_mod_save_put_map(map, &state);
    }
    port_mod_save_done();
    return section();
}

static void items_by_name() {
    PortModLyingItem found{};
    PortModItemState state;

    port_mod_save_new_game();
    maps = {{60, "keep"}};
    items = {"cave/axe", "keep/key"};
    auto bytes = save_items(8, {{5, 381, -1, {1, 2, 3, 4}}, {60, 135, 200, {}}});
    port_mod_save_new_game();
    check("a new game has no item of it", !port_mod_save_get_item(380, &state) && port_mod_save_get_held(PORT_MOD_HELD_WEAPON) == -1);
    check("items are read back", load(bytes) == PORT_MOD_SECTION_OK && item_is("cave/axe", 8) && item_is("keep/key", 9));
    check("what is held too", port_mod_save_get_held(PORT_MOD_HELD_WEAPON) == 380 &&
                                  port_mod_save_get_held(PORT_MOD_HELD_AMULET) == 380 && port_mod_save_get_held(PORT_MOD_HELD_HELM) == -1);
    check("what lies in a map", port_mod_save_get_lying(0, &found) && found.map == 5 && found.item == 381 &&
                                    found.trigger == -1 && found.record[3] == 4);
    check("the disc's item on a mod's trigger", port_mod_save_get_lying(1, &found) && found.map == 60 && found.item == 135 &&
                                                    found.trigger == 200);
    check("no more", !port_mod_save_get_lying(2, &found));
    check("its exact state is this game's", port_mod_section_same_numbers());

    items = {"aaa/new", "cave/axe", "keep/key"};
    check("under other numbers", load(bytes) == PORT_MOD_SECTION_OK && item_is("cave/axe", 8) && item_is("keep/key", 9) &&
                                     port_mod_save_get_held(PORT_MOD_HELD_WEAPON) == 381 && port_mod_save_get_lying(0, &found) &&
                                     found.item == 382);
    check("the exact state is another game's", !port_mod_section_same_numbers());
    check("one the save has none of is as it begins", !port_mod_save_get_item(380, &state));
}

static std::vector<std::uint8_t> save_magic(const std::vector<int> &known, int in_hand) {
    port_mod_save_begin();
    for (const auto &[row, name] : magics)
        port_mod_save_put_magic(row, std::find(known.begin(), known.end(), row) != known.end());
    if (in_hand >= 0)
        port_mod_save_put_held(PORT_MOD_HELD_SPELL, in_hand);
    port_mod_save_done();
    return section();
}

static void magic_by_name() {
    port_mod_save_new_game();
    items.clear();
    magics = {{210, "cave/bolt"}, {211, "cave/ice"}, {212, "keep/light"}};
    auto bytes = save_magic({210, 212}, 212);
    port_mod_save_new_game();
    check("a new game knows no magic", !port_mod_save_knows_magic(210) && port_mod_save_get_held(PORT_MOD_HELD_SPELL) == -1);
    check("magic learned is read back", load(bytes) == PORT_MOD_SECTION_OK && port_mod_save_knows_magic(210) && !port_mod_save_knows_magic(211) &&
                                            port_mod_save_knows_magic(212) && !port_mod_save_knows_magic(5));
    check("and what is in hand", port_mod_save_get_held(PORT_MOD_HELD_SPELL) == 212 && port_mod_save_get_held(PORT_MOD_HELD_WEAPON) == -1);
    check("its exact state is this game's", port_mod_section_same_numbers());
    magics = {{210, "aaa/first"}, {256, "cave/bolt"}, {300, "keep/light"}};
    check("under other rows", load(bytes) == PORT_MOD_SECTION_OK && !port_mod_save_knows_magic(210) && port_mod_save_knows_magic(256) &&
                                  port_mod_save_get_held(PORT_MOD_HELD_SPELL) == 300);
    check("the exact state is another game's", !port_mod_section_same_numbers());

    magics = {{210, "keep/light"}};
    mods["cave"].applied = 0;
    check("magic of a mod that is not there", load(bytes) == PORT_MOD_SECTION_MISSING);
    bytes = save_magic({}, -1);
    mods["cave"].applied = 1;
    magics = {{210, "cave/bolt"}, {212, "keep/light"}};
    check("is back with it, and what was forgotten is not", load(bytes) == PORT_MOD_SECTION_OK && port_mod_save_knows_magic(210) &&
                                                                !port_mod_save_knows_magic(212) && port_mod_save_get_held(PORT_MOD_HELD_SPELL) == -1);
    port_mod_save_new_game();
    auto none = ModSection::read(save_magic({}, -1));
    check("nothing learned: nothing of the mods' in it", none && none->mods().empty() && !none->knows_magic("cave/bolt"));
    magics.clear();
}

static void items_missing() {
    PortModLyingItem found{};

    port_mod_save_new_game();
    maps = {{60, "keep"}};
    items = {"cave/axe", "keep/key"};
    auto bytes = save_items(20, {{5, 380, -1, {9}}, {5, 381, -1, {7}}});
    items = {"keep/key"};
    mods["cave"].applied = 0;
    check("the mod is told of", load(bytes) == PORT_MOD_SECTION_MISSING);
    check("the hand is empty", port_mod_save_get_held(PORT_MOD_HELD_WEAPON) == -1);
    check("only the other's item lies there", port_mod_save_get_lying(0, &found) && found.item == 380 && found.record[0] == 7 &&
                                                  !port_mod_save_get_lying(1, &found));
    for (int i = 0; i < 3; i++)
        bytes = save_items(30 + i, {});
    load(bytes);
    check("three saves later there is nothing of the other's there", !port_mod_save_get_lying(0, &found));
    mods["cave"].applied = 1;
    items = {"cave/axe", "keep/key"};
    check("and the missing mod's things are back", load(bytes) == PORT_MOD_SECTION_OK && item_is("cave/axe", 20) &&
                                                       item_is("keep/key", 32) && port_mod_save_get_lying(0, &found) &&
                                                       found.item == 380 && found.record[0] == 9);
    // nothing of it any more: no entry, and its mod not asked for
    port_mod_save_begin();
    port_mod_save_put_item(380, nullptr);
    port_mod_save_put_item(381, nullptr);
    port_mod_save_done();
    auto read = ModSection::read(section());
    check("items as they begin take no room", read && !read->item("cave/axe") && read->mods().size() == 1 && read->mods()[0].id == "keep");
    items.clear();
    maps.clear();
}

// a section of any JSON: zlib with what it holds not packed
static std::vector<std::uint8_t> section_of(const std::string &json) {
    std::vector<std::uint8_t> out = {'H', 'L', 'M', 'O', 'D', 'S', 0, 0, 1, 0, 0, 0};
    std::uint32_t a = 1, b = 0, size = (std::uint32_t)json.size();
    auto put = [&](std::uint32_t v, int bytes) {
        for (int i = 0; i < bytes; i++)
            out.push_back((std::uint8_t)(v >> (8 * i)));
    };
    put(size, 4);
    put(size + 11, 4);
    put(0x0178, 2);
    put(1, 1);
    put(size, 2);
    put(~size, 2);
    for (char c : json) {
        out.push_back((std::uint8_t)c);
        a = (a + (std::uint8_t)c) % 65521;
        b = (b + a) % 65521;
    }
    for (std::uint32_t sum : {b, a}) {
        out.push_back((std::uint8_t)(sum >> 8));
        out.push_back((std::uint8_t)sum);
    }
    return out;
}

// JSON that is JSON but not what is expected: every value replaced by one of another kind
static void odd_json() {
    const std::string whole = R"({"mods":{"cave":{"name":"C","version":"1"}},"maps":{"keep/060":{"number":60,"visited":true,"script_flags":"00"}},)"
                              R"("items":{"cave/axe":{"count":3,"shops":[0,0,1,0,0],"closed":true,"level":"00ff"}},"held":{"weapon":"cave/axe"},)"
                              R"("lying":[{"map":5,"item":"cave/axe","record":"0a"},{"map":"keep/060","item":"135","trigger":200}],)"
                              R"("place":{"map":"keep/060","position":[1,2,3],"rotation":[0,0,0]},"item_numbers":"00"})";
    maps = {{60, "keep"}};
    items = {"cave/axe"};
    PortModItemState state;
    check("one made by hand is read", load(section_of(whole)) == PORT_MOD_SECTION_OK && port_mod_save_get_item(380, &state) &&
                                          state.count == 3 && state.shop_stock[2] == 1 && state.closed);
    int read = 0;
    for (const char *odd : {"null", "[]", "{}", "-1", "1e99", "\"x\"", "\"99999999999\"", "[[[]]]", "true"}) {
        for (std::size_t at = whole.find(':'); at != std::string::npos; at = whole.find(':', at + 1)) {
            std::size_t end = at + 1;
            for (int depth = 0; end < whole.size(); end++) {
                char c = whole[end];
                depth += (c == '{' || c == '[') - (c == '}' || c == ']');
                if (depth < 0 || (depth == 0 && c == ','))
                    break;
            }
            load(section_of(whole.substr(0, at + 1) + odd + whole.substr(end)));
            PortModLyingItem lying;
            PortModPlace place;
            port_mod_save_get_item(380, &state);
            port_mod_save_get_place(&place);
            port_mod_save_get_held(PORT_MOD_HELD_WEAPON);
            for (int i = 0; port_mod_save_get_lying(i, &lying); i++)
                check("a lying item is in a map there is", lying.map >= 0 && lying.map < 128 && lying.item >= 0);
            save_items(1, {});
            read++;
        }
    }
    check("odd ones are read for what they are", read > 100);
    items.clear();
    maps.clear();
}

// every bit flipped, every length: read or refused, never worse (the sanitizers watch)
static void damaged() {
    port_mod_save_new_game();
    maps = {{60, "keep"}};
    const auto bytes = save({{60, 0x33}}, 60);
    int read = 0;
    for (std::size_t size = 0; size < bytes.size(); size++)
        read += ModSection::read({bytes.data(), size}).has_value();
    check("no part of one is taken for a whole", read == 0);
    std::mt19937 random(4);
    for (int i = 0; i < 20000; i++) {
        auto bad = bytes;
        for (unsigned n = 1 + random() % 4; n > 0; n--)
            bad[random() % bad.size()] = (std::uint8_t)random();
        load(bad);
        map_is(60, 0);
        save({{60, 1}}, 60);
    }
    check("damaged ones are read or refused", true);
    // whole, but the JSON says odd things
    ModSection odd;
    check("an empty one is empty", odd.empty() && ModSection::read(odd.bytes()).has_value());
}

int main() {
    without_mods();
    round_trip();
    renumbered();
    missing_mod();
    unknown_kept();
    scripts_saves();
    damaged();
    items_by_name();
    items_missing();
    magic_by_name();
    odd_json();
    std::printf("%d of %d checks failed\n", failed, checked);
    return failed != 0;
}
