// Mods' items, creatures and magic (port/content): numbers, the tables made longer, changes, shops, and what is wrong told and
// left out.
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "content.hpp"

using namespace port::content;

static int failed, checks;

static void check(bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        std::printf("FAIL %s\n", what);
    }
}

struct Game {
    std::array<Bytes, 4> tables;
    std::vector<std::string> problems, texts;
    Tools tools;

    Game() {
        for (int t = 0; t < 4; t++) {
            const TableInfo &info = table_info(static_cast<ParamTable>(t));
            tables[t].resize(static_cast<std::size_t>(info.disc_rows) * info.record_size);
            for (std::size_t i = 0; i < tables[t].size(); i++) {
                tables[t][i] = static_cast<std::uint8_t>(i / info.record_size * 7 + i % info.record_size + t);
            }
        }
        tools.add_message = [this](const char *text) { texts.push_back(text); return 8000 - static_cast<int>(texts.size()); };
        tools.write_name = [](const char *name, std::uint8_t *to, std::size_t room) {
            std::memset(to, 0xFF, room);
            std::memcpy(to, name, std::min(std::strlen(name), room));
        };
        tools.problem = [this](const std::string &line) { problems.push_back(line); };
    }
    const std::uint8_t *row(ParamTable table, int item) const {
        const TableInfo &info = table_info(table);
        return tables[static_cast<std::size_t>(table)].data() + static_cast<std::size_t>(item - info.first_item) * info.record_size;
    }
    bool told(const char *part) const {
        for (const std::string &line : problems) {
            if (line.find(part) != std::string::npos) {
                return true;
            }
        }
        return false;
    }
};

static int get16(const std::uint8_t *p) { return static_cast<std::int16_t>(p[0] | p[1] << 8); }

static void items_are_made() {
    Game game;
    const Game before;
    Content content;
    content.add("b-mod", R"({"format": 1, "items": {"key": {"like": 47, "name": "Iron Key", "text": "Cold."}}})", game.tools);
    content.add("a-mod", R"({"format": 1, "items": {
        "sword": {"like": 183, "name": "Thirst", "attack": [40, 0, -5, 0, 0, 0, 0, 0, 1], "weight": 1.2, "reach": 320.5},
        "helm": {"like": 273, "defence": [1, 2, 3, 4, 5, 6, 7, 8, 9]},
        "herb": {"like": 6, "hp_heal": 300, "only_one": true, "after_use": 2, "turns_into": "b-mod/key"}}})", game.tools);
    content.build(game.tables, game.tools);

    check(game.problems.empty(), "nothing is wrong");
    check(content.limit() == 384, "four items after the game's");
    check(content.number("b-mod/key") == 380 && content.number("a-mod/helm") == 381 && content.number("a-mod/herb") == 382 &&
              content.number("a-mod/sword") == 383, "mods in their order, items by name");
    check(content.number("23") == 23 && content.number("380") == -1 && content.number("key") == -1, "the game's by number");
    check(std::strcmp(content.name(383), "a-mod/sword") == 0 && content.name(23) == nullptr, "a number's name");
    check(content.like(383) == 183 && content.like(23) == 23 && content.like(384) == -1 && content.like(-1) == -1, "what each is like");
    check(content.text(380) == 7999 && content.text(381) == 0 && game.texts[0] == "Cold.", "the text is the game's message");

    const std::uint8_t *sword = game.row(ParamTable::weapon, 383), *like = before.row(ParamTable::weapon, 183);
    check(get16(sword) == 40 && get16(sword + 4) == -5 && get16(sword + 16) == 1, "its attack");
    float reach = 0;
    std::memcpy(&reach, sword + 0x74, 4);
    check(reach == 320.5f, "its reach");
    check(std::memcmp(sword + 0x12, like + 0x12, 0x74 - 0x12) == 0, "the rest of the weapon as the one it is like");
    check(game.row(ParamTable::name, 383)[0x33] == 12, "1.2 kg in tenths");
    check(std::memcmp(game.row(ParamTable::name, 383), "Thirst\xFF", 7) == 0, "its name");
    check((game.row(ParamTable::name, 383)[0x32] & 0x0C) == 0x04, "it is there to be had");
    check(get16(game.row(ParamTable::worn, 381) + 16) == 9, "the helmet's defence");
    const std::uint8_t *herb = game.row(ParamTable::carried, 382);
    check(get16(herb + 4) == 300 && (herb[0x0E] & 2) != 0 && herb[1] >> 4 == 2 && get16(herb + 2) == 380, "the herb's fields, and another mod's item");
    for (int t = 0; t < 4; t++) {
        check(std::memcmp(game.tables[t].data(), before.tables[t].data(), before.tables[t].size()) == 0, "the game's own rows are as they were");
    }
}

static void changes_and_shops() {
    Game game;
    Content content;
    content.add("one", R"({"format": 1, "changes": {"6": {"hp_heal": 80, "mp_heal": 5}},
        "items": {"tea": {"like": 6}},
        "shops": {"0": {"tea": {"stock": 3, "price": 40, "pays": 4}, "6": {"stock": "endless"}}}})", game.tools);
    content.add("two", R"({"format": 1, "changes": {"6": {"hp_heal": 90}}, "shops": {"4": {"one/tea": {"price": 0}}}})", game.tools);
    std::vector<std::string> overlaps;
    game.tools.overlap = [&overlaps](const std::string &earlier, const std::string &later, const std::string &what) {
        overlaps.push_back(earlier + " " + later + " " + what);
    };
    content.build(game.tables, game.tools);
    check(overlaps == std::vector<std::string>{"one two item 6's hp_heal"}, "the one field both change is told of");
    check(game.problems.empty(), "nothing is wrong with them");
    const std::uint8_t *herb = game.row(ParamTable::carried, 6);
    check(get16(herb + 4) == 90 && get16(herb + 6) == 5, "two mods' changes to one item, field by field");
    check(get16(game.row(ParamTable::carried, 380) + 4) == 90, "an item like it is like it as changed");
    const auto &lines = content.shop_lines();
    check(lines.size() == 3, "three lines");
    check(lines.size() == 3 && lines[0].shop == 0 && lines[0].item == 380 && lines[0].stock == 3 && lines[0].price == 40 && lines[0].pays == 4, "a mod's own item in a shop");
    check(lines.size() == 3 && lines[1].item == 6 && lines[1].stock == PORT_CONTENT_ENDLESS && lines[1].price == -1, "an endless one");
    check(lines.size() == 3 && lines[2].shop == 4 && lines[2].item == 380 && lines[2].stock == -1 && lines[2].price == 0, "another mod's item");
}

static void models() {
    Game game;
    std::vector<ModelOfItem> asked;
    game.tools.make_model = [&asked](const ModelOfItem &model) {
        asked.push_back(model);
        return model.path == "bad.glb" ? std::string("it is bad") : std::string();
    };
    Content content;
    content.add("m", R"({"format": 1, "items": {"sword": {"like": 183, "model": "sword.glb"}, "lamp": {"like": 6, "model": "bad.glb"},
        "odd": {"like": 6, "model": 3}}, "changes": {"6": {"model": "herb.glb"}}})", game.tools);
    content.build(game.tables, game.tools);
    const auto file_number = [&game](int item) { return get16(game.row(ParamTable::name, item) + 0x30); };
    const auto made = [&asked](const char *path) {
        const auto found = std::find_if(asked.begin(), asked.end(), [&](const ModelOfItem &m) { return m.path == path; });
        return found != asked.end() ? *found : ModelOfItem{"", "", -1, -1, -1};
    };
    // (the changes first; then the mod's items by name: lamp 380, odd 381, sword 382)
    check(asked.size() == 3, "a model asked for of each with a file's name");
    check(made("herb.glb").like == 6 && made("herb.glb").number == PORT_CONTENT_FIRST_MODEL && file_number(6) == PORT_CONTENT_FIRST_MODEL,
          "a change gives one of the game's a model");
    const ModelOfItem sword = made("sword.glb");
    check(sword.mod == "m" && sword.like == 183 && sword.like_number == file_number(183) && sword.number == PORT_CONTENT_FIRST_MODEL + 1 &&
              file_number(382) == sword.number,
          "the sword's, like the katana's, with its files' number");
    check(made("bad.glb").like_number == PORT_CONTENT_FIRST_MODEL && file_number(380) == PORT_CONTENT_FIRST_MODEL &&
              game.told("m/lamp: its model bad.glb is left out: it is bad"),
          "a bad one is told, and the like's kept (the herb's, as changed)");
    check(game.told("m/odd: its model is left out") && file_number(381) == PORT_CONTENT_FIRST_MODEL, "a model that is not a name");
}

static void what_is_wrong() {
    Game game;
    Content content;
    check(!content.add("m", "{", game.tools) && !content.add("m", R"({"format": 2})", game.tools) && !content.add("m", "[]", game.tools), "not ours");
    check(content.empty(), "and nothing taken");
    game.problems.clear();
    content.add("m", R"({"format": 1, "items": {
        "Big": {"like": 6}, "123": {"like": 6}, "far": {"like": 380}, "none": {}, "word": 5,
        "ok": {"like": 6, "attack": [1,2,3,4,5,6,7,8,9], "hp_heal": 70000, "mp_heal": "x", "cures": 64, "odd": 1, "turns_into": "nowhere"},
        "blade": {"like": 160, "attack": [1, 2], "ammunition": 380}},
        "changes": {"380": {}, "x": {}, "7": 3},
        "shops": {"5": {}, "x": {}, "2": {"nothing": {}, "ok": {"stock": 100}, "6": 4}}})", game.tools);
    content.build(game.tables, game.tools);
    check(content.limit() == 382, "only the two good ones");
    for (const char *part : {"m/Big is left out", "m/123 is left out", "m/far is left out", "m/none is left out", "m/word is left out",
                             "m/ok: \"attack\"", "m/ok: \"hp_heal\"", "m/ok: \"mp_heal\"", "m/ok: \"cures\"", "m/ok: \"odd\"", "m/ok: \"turns_into\"",
                             "m/blade: \"attack\"", "m/blade: \"ammunition\"", "item 380 is left out", "item x is left out", "item 7 is left out",
                             "shop 2's \"nothing\"", "shop 2's \"ok\"", "shop 2's \"6\"", "a shop is left out"}) {
        check(game.told(part), part);
    }
    check(content.shop_lines().empty(), "no line of a shop");
}

static void thousands() {
    Game game;
    Content content;
    std::string json = R"({"format": 1, "items": {)";
    for (int i = 0; i < 4000; i++) {
        json += (i ? ", \"i" : "\"i") + std::to_string(i) + "\": {\"like\": " + std::to_string(i % 380) + "}";
    }
    content.add("many", json + "}}", game.tools);
    content.build(game.tables, game.tools);
    check(content.limit() == PORT_CONTENT_ITEM_ROOM, "as many as there is room for");
    check(game.problems.size() == 4000 - (PORT_CONTENT_ITEM_ROOM - 380), "the rest told of");
}

static std::int32_t get32(const std::uint8_t *p) {
    std::int32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

// chr.prm: 256 records, then data they point into; the mods' kinds go between, the offsets follow the data
static void creatures() {
    constexpr std::size_t kRecord = 0x450, kRecords = 256 * kRecord;
    Bytes chr(kRecords + 64);
    for (std::size_t i = 0; i < chr.size(); i++) {
        chr[i] = static_cast<std::uint8_t>(i * 13);
    }
    for (std::size_t r = 0; r < kRecords; r += kRecord) { // no offsets, but kind 5's sound list
        std::memset(chr.data() + r + 0x130, 0, 0x100);
    }
    const std::int32_t sound = static_cast<std::int32_t>(kRecords + 8);
    std::memcpy(chr.data() + 5 * kRecord + 0x1B0 + 4, &sound, 4);
    const Bytes before = chr;

    Game game;
    Content content;
    check(content.add("m", R"({"format": 1, "items": {"gem": {"like": 6}},
        "creatures": {"lord": {"like": 5, "hit_points": 400, "drop": "gem", "drop_chance": 50, "size": 150,
                               "resistances": [100, 0, 0, 0, 0, 0, 0, 0, -20], "behaviour": "scripts/lord.gd"},
                      "Bad": {"like": 5}, "far": {"like": 256}, "odd": {"like": 5, "wings": 2},
                      "shaped": {"like": 5, "model": "bodies/shaped.glb", "actions": {"0": "Stand", "3": "Walk", "4": "Fly", "40": "Walk"}},
                      "unshaped": {"like": 5, "model": "bodies/none.glb"},
                      "mindful": {"like": 5, "thinks": true, "behaviour": "scripts/mind.gd",
                                  "melee": [null, {"weight": 9, "hits": [{"attack": [1, 2, 3, 4, 5, 6, 7, 8, -9], "mp_damage": 5,
                                                                          "frames": [10, 20], "knockback": 1}, null, {"half_arc": 45}]},
                                            {"claws": 1}],
                                  "ranged": [{"delay": 4, "shots": [{"point": 7, "frame": 12}]}, 3, {}, {}]},
                      "mindless": {"like": 5, "thinks": true}},
        "creature_changes": {"5": {"experience": 77, "behaviour": "scripts/five.gd"}, "300": {"experience": 1}}})",
                      game.tools),
          "a mod with creatures is taken");
    content.build(game.tables, game.tools);
    std::vector<BodyOfCreature> bodies;
    const MakeBody make_body = [&bodies](const BodyOfCreature &body, std::vector<std::string> *motions) {
        if (body.path != "bodies/shaped.glb") {
            return std::string("there is no such file");
        }
        bodies.push_back(body);
        *motions = {"Walk", "Stand"};
        return std::string();
    };
    const std::uint8_t like_flags_high = chr[5 * kRecord + 0x11];
    check(content.creatures().build(chr, content, make_body, game.tools.problem), "chr.prm is made");
    const int lord = content.creatures().number("m/lord");
    check(lord == 256 && content.creatures().number("m/odd") == 259 && content.creatures().limit() == 262,
          "the kinds have numbers after the disc's, by name");
    check(chr.size() == before.size() + 6 * kRecord, "  chr.prm is six records longer");
    check(std::equal(before.begin() + kRecords, before.end(), chr.begin() + kRecords + 6 * kRecord),
          "  what followed the disc's records is after them");
    const std::uint8_t *mindful = chr.data() + static_cast<std::size_t>(content.creatures().number("m/mindful")) * kRecord;
    check(mindful[2] == PORT_CONTENT_SCRIPT_MIND && chr[static_cast<std::size_t>(lord) * kRecord + 2] == chr[5 * kRecord + 2],
          "a kind that thinks has the script's entity type; the others their like's");
    check(!game.told("no behaviour"), "  one that thinks with no behaviour is not wrong: the mod's story or script may tell it what to do");
    {
        const std::uint8_t *like = chr.data() + 5 * kRecord;
        const std::uint8_t *second = mindful + 0x240 + 0x88, *hit = second + 0x10;
        check(std::equal(like + 0x240, like + 0x2C8, mindful + 0x240) && second[0] == 9 && second[1] == like[0x2C8 + 1],
              "a melee attack left null is the like's; one given changes only its fields");
        check(get16(hit) == 1 && get16(hit + 16) == -9 && hit[0x1F] == 5 && (hit[0x1E] & 3) == 3 && get16(hit + 0x24) == 10 &&
                  get16(hit + 0x26) == 20,
              "  its hit's attack, MP taken (and taking it), knockback and frames");
        check(std::equal(like + 0x2C8 + 0x38, like + 0x2C8 + 0x60, second + 0x38) && get16(second + 0x60 + 0x22) == 45,
              "  a hit left null is the like's; another changes");
        check(mindful[0x3D8 + 2] == 4 && mindful[0x3D8 + 0x10 + 1] == 7 && get16(mindful + 0x3D8 + 0x12) == 12 &&
                  mindful[0x3D8 + 0x10] == like[0x3D8 + 0x10],
              "  a ranged attack and its shot's point and frame");
        check(game.told("claws") && game.told("ranged 2 is left out") && game.told("only the first 3"),
              "  a field of none, an attack not an object and too many are told");
    }
    const std::uint8_t *shaped = chr.data() + static_cast<std::size_t>(content.creatures().number("m/shaped")) * kRecord;
    const std::uint8_t *unshaped = chr.data() + static_cast<std::size_t>(content.creatures().number("m/unshaped")) * kRecord;
    check(bodies.size() == 1 && bodies[0].like_file == (chr[5 * kRecord] | chr[5 * kRecord + 1] << 8) && bodies[0].mod == "m" &&
              bodies[0].room == ((like_flags_high & 0x80) != 0 ? 0x100000U : 0x80000U),
          "a kind's model is made from its like's file, in the room its like has");
    check((shaped[0] | shaped[1] << 8) == Creatures::kFirstBodyFile && get16(unshaped) == get16(chr.data() + 5 * kRecord),
          "  its file is its own; one whose model cannot be made keeps its like's");
    check(shaped[0x60] == 1 && shaped[0x63] == 0, "  its actions play its motions by name");
    bool others = true;
    for (std::size_t slot = 0; slot < 32; slot++) {
        const std::uint8_t like_motion = chr[5 * kRecord + 0x60 + slot];
        if (slot != 0 && slot != 3) {
            others = others && shaped[0x60 + slot] == (like_motion < 2 ? like_motion : 0);
        }
    }
    check(others, "  the others the like's, or its first where the like's is past its motions");
    check(game.told("action 4") && game.told("\"40\"") && game.told("none.glb"),
          "  an action of no motion, one not the game's and a model not made are told");
    const std::uint8_t *made = chr.data() + 256 * kRecord;
    check(get16(made + 0x0A) == 400 && made[0xD2] == 150 && made[0x236] == 50 && get16(made + 0x232) == 380 &&
              get16(made + 0xD4) == 100 && get16(made + 0xD4 + 16) == -20,
          "  the kind has its fields, its drop by the item's name");
    check(get16(made + 0x0E) == 77, "  and is like the kind as it was changed");
    check(std::equal(made + 0x240, made + kRecord, chr.data() + 5 * kRecord + 0x240), "  the rest is the like's");
    check(get32(chr.data() + 5 * kRecord + 0x1B4) == sound + static_cast<std::int32_t>(6 * kRecord) &&
              get32(made + 0x1B4) == sound + static_cast<std::int32_t>(6 * kRecord),
          "  offsets into the moved data are moved, the copy's too");
    check(std::string(content.creatures().behaviour(lord)) == "m/scripts/lord.gd" &&
              std::string(content.creatures().behaviour(5)) == "m/scripts/five.gd" &&
              content.creatures().behaviour(6) == nullptr && std::string(content.creatures().name(lord)) == "m/lord",
          "  behaviours and names");
    check(game.told("m/Bad") && game.told("m/far") && game.told("wings") && game.told("\"300\""),
          "a bad name, a like not the game's, a field there is not and a kind there is not are told");

    Bytes short_file(100);
    check(!content.creatures().build(short_file, content, make_body, game.tools.problem) && short_file.size() == 100,
          "a chr.prm not the disc's is left as it is");
    Bytes full(Creatures::kRoom - kRecord);
    check(!content.creatures().build(full, content, make_body, game.tools.problem) && game.told("room"),
          "kinds past the game's room are told");
}

// magic.prm: 256 rows; a mod's magic goes in the rows the disc leaves unused, a copy of its like's
static void magic() {
    constexpr std::size_t kRecord = 0x110;
    Bytes prm(Magics::kRows * kRecord);
    for (std::size_t i = 0; i < prm.size(); i++) {
        prm[i] = static_cast<std::uint8_t>(i * 7);
    }
    const Bytes before = prm;

    Game game;
    Content content;
    check(content.add("m", R"({"format": 1, "items": {"staff": {"like": 160, "magic": "bolt", "second_magic": 7}},
        "magic": {"bolt": {"like": 1, "name": "Blood Bolt", "text": "It bites.", "attack": [0, 0, 0, 0, 0, 0, 0, 0, 120], "mp_cost": 4,
                           "behaviour": "scripts/bolt.gd"},
                  "ice": {"like": 2}, "Bad": {"like": 1}, "far": {"like": 256}, "odd": {"like": 1, "wings": 2},
                  "sly": {"like": 1, "behaviour": "../out.gd"}},
        "magic_changes": {"1": {"mp_cost": 3, "text": "No.", "behaviour": "scripts/one.gd"}, "300": {"mp_cost": 1}}})",
                      game.tools),
          "a mod with magic is taken");
    std::uint8_t *like = const_cast<std::uint8_t *>(game.row(ParamTable::weapon, 160));
    std::fill_n(like + 0x4A, 4, std::uint8_t{0}); // (as most weapons: no frames to ask for a first magic in)
    content.build(game.tables, game.tools);
    const std::span<const int> free = Magics::free_rows();
    Magics &magics = content.magics();
    check(magics.row("m/bolt") == free[0] && magics.row("m/ice") == free[1] && magics.row("m/odd") == free[2] &&
              magics.row("m/sly") == -1 && magics.row("12") == 12 && magics.row("m/none") == -1 && magics.row("256") == -1,
          "the magic has free rows, by name; the game's by number");
    const std::uint8_t *staff = game.row(ParamTable::weapon, content.number("m/staff"));
    check(get16(staff + 0x42) == free[0] && get16(staff + 0x52) == 7, "a weapon casts magic by its name or number");
    check(get16(staff + 0x44) == get16(staff + 0x78) && get16(staff + 0x4A) == 1 && get16(staff + 0x4C) == get16(staff + 0x7A),
          "  as it strikes, as its like has no frames for one");

    check(magics.build(prm, content, game.tools.write_name, game.tools.add_message, game.tools.problem), "magic.prm is made");
    check(prm.size() == before.size(), "  no longer than the disc's");
    const std::uint8_t *bolt = prm.data() + static_cast<std::size_t>(free[0]) * kRecord;
    const std::uint8_t *one = prm.data() + kRecord;
    check(get16(one + 0xFC) == 3, "  a change is made");
    check(std::memcmp(bolt, "Blood Bolt", 10) == 0 && bolt[10] == 0xFF && get16(bolt + 0xFC) == 4 &&
              get16(bolt + 0x34 + 16) == 120,
          "  the magic has its name and fields");
    check(std::equal(bolt + 0x46, bolt + 0xFC, one + 0x46) && std::equal(bolt + 0xFE, bolt + kRecord, one + 0xFE),
          "  the rest is the like's");
    const std::uint8_t *ice = prm.data() + static_cast<std::size_t>(free[1]) * kRecord;
    check(std::memcmp(ice, "ice", 3) == 0 && std::equal(ice + 0x30, ice + kRecord, before.data() + 2 * kRecord + 0x30),
          "  one with no name is called by its own");
    for (int row = 2; row < Magics::kRows; row++) {
        if (row != free[0] && row != free[1] && row != free[2] &&
            !std::equal(prm.begin() + row * static_cast<std::ptrdiff_t>(kRecord), prm.begin() + (row + 1) * static_cast<std::ptrdiff_t>(kRecord),
                        before.begin() + row * static_cast<std::ptrdiff_t>(kRecord))) {
            check(false, "  no other row changes");
            break;
        }
    }
    check(std::string(magics.behaviour(free[0])) == "m/scripts/bolt.gd" && std::string(magics.behaviour(1)) == "m/scripts/one.gd" &&
              magics.behaviour(free[1]) == nullptr && magics.behaviour(2) == nullptr &&
              std::string(magics.name(free[0])) == "m/bolt" && magics.name(1) == nullptr && magics.name(free[5]) == nullptr,
          "  behaviours and names");
    check(game.told("m/Bad") && game.told("m/far") && game.told("wings") && game.told("\"300\"") && game.told("m/sly"),
          "a bad name, a like not the game's, a field there is not, a row there is not and a script out of the mod are told");

    check(game.texts.size() == 1 && game.texts[0] == "It bites." && magics.text(free[0]) == 7999 && magics.text(free[1]) == 0 &&
              magics.text(1) == 0 && magics.like(free[0]) == 1 && magics.like(free[1]) == 2 && magics.like(1) == -1 && game.told("text.json"),
          "  its text and what it is like");

    Bytes short_file(100);
    check(!magics.build(short_file, content, game.tools.write_name, game.tools.add_message, game.tools.problem) && short_file.size() == 100,
          "a magic.prm not the disc's is left as it is");

    // more than the disc leaves unused go after its rows
    std::string many = R"({"format": 1, "magic": {)";
    for (int i = 0; i < Magics::most() + 1; i++) {
        many += (i > 0 ? "," : "") + std::string("\"s") + std::to_string(1000 + i) + "\": {\"like\": 1, \"mp_cost\": " + std::to_string(i % 900) + "}";
    }
    Game crowded;
    Content full;
    full.add("n", many + "}}", crowded.tools);
    Magics &all = full.magics();
    check(all.row("n/s1030") == free[30] && all.row("n/s1031") == 256 && all.row("n/s1798") == 1023 && all.limit() == 1024 &&
              magics.limit() == 256,
          "magic past the disc's unused rows goes after its rows");
    check(all.row("n/s1799") == -1 && crowded.told("room"), "magic past the game's room is told");
    check(std::string(all.name(256)) == "n/s1031" && all.name(1024) == nullptr && all.name(-1) == nullptr && all.name(255) == nullptr,
          "  by name, none past the last");
    prm = before;
    check(all.build(prm, full, crowded.tools.write_name, crowded.tools.add_message, crowded.tools.problem) && prm.size() == 1024 * kRecord, "the longer magic.prm is made");
    check(get16(prm.data() + 256 * kRecord + 0xFC) == 31 && get16(prm.data() + 1023 * kRecord + 0xFC) == 798 &&
              std::equal(prm.begin() + 255 * kRecord, prm.begin() + 256 * kRecord, before.begin() + 255 * kRecord),
          "  each row its own, the disc's last as it was");
}

static float get_real(const std::uint8_t *at) {
    float value = 0;
    std::memcpy(&value, at, sizeof(value));
    return value;
}

// sfx.prm: 1024 records; a mod's effects go after them, each a copy of its like's, with another's look, then its fields
static void effects() {
    constexpr std::size_t kRecord = 0x120;
    Bytes prm(Effects::kDisc * kRecord);
    for (std::size_t i = 0; i < prm.size(); i++) {
        prm[i] = static_cast<std::uint8_t>(i / kRecord * 3 + i % kRecord);
    }
    const auto disc = [&prm](int number) { return prm.data() + static_cast<std::size_t>(number) * kRecord; };
    for (int number = 0; number < Effects::kDisc; number++) {
        for (std::size_t i = 0; i < 16; i++) {
            const float size = static_cast<float>(number + 1);
            std::memcpy(disc(number) + i * 4, &size, sizeof(size));
        }
    }
    const std::uint8_t colours[] = {200, 100, 0, 128, 50, 100, 0, 64, 0, 0, 0, 9, 255, 255, 255, 1};
    std::memcpy(disc(7) + 0x80, colours, sizeof(colours));
    // what they set off: 3 -> 20 and 21, and ends in 21; 21 -> 20 again and 3; 20, which moves the way of 5, sends out 22; all others none
    for (int number = 0; number < Effects::kDisc; number++) {
        std::fill_n(disc(number) + 0x10C, 6, std::uint8_t{0xFF});
        disc(number)[0x100] = disc(number)[0x101] = 0;
        disc(number)[0x118] = disc(number)[0x119] = 0xFF;
    }
    const auto set_off = [&disc](int number, std::size_t at, int other) {
        disc(number)[at] = static_cast<std::uint8_t>(other);
        disc(number)[at + 1] = static_cast<std::uint8_t>(other >> 8);
    };
    set_off(3, 0x10C, 20);
    set_off(3, 0x10E, 21);
    set_off(3, 0x118, 21);
    set_off(21, 0x10C, 20);
    set_off(21, 0x110, 3);
    set_off(20, 0x100, 5);
    set_off(20, 0xEC, 22);
    const Bytes before = prm;

    Game game;
    Content content;
    check(content.add("m", R"({"format": 1,
        "magic": {"bolt": {"like": 1, "effect": "star"}, "old": {"like": 1, "effect": 40}, "none": {"like": 1, "effect": "moon"}},
        "effects": {"star": {"like": 3, "looks_like": 7, "tint": "#ff8000", "size": 250, "speed": 30, "gravity": 9, "times": 4, "on_end": "burst", "then": [21, null, "whole"],
                             "parts": {"20": {"size": 100, "times": 9}, "23": {"times": 9}, "21": 4}},
                    "burst": {"like": 5, "colours": [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16], "on_end": null, "then": [1, 2, "moon"]},
                    "whole": {"like": 3, "size": 300},
                    "wrong": {"like": 1, "tint": "red", "size": 0, "times": 0, "wings": 1, "looks_like": 1024, "colours": [1], "on_end": "moon"},
                    "Bad": {"like": 1}, "far": {"like": 1024}, "half": {"like": 1.5}, "nothing": 3},
        "effect_changes": {"40": {"size": 50}, "1024": {"size": 50}, "41": {"parts": {}}, "42": 7}})",
                      game.tools),
          "a mod with effects is taken");
    content.build(game.tables, game.tools);
    Effects &all = content.effects();
    check(all.number("m/burst") == 1024 && all.number("m/star") == 1025 && all.number("m/whole") == 1026 && all.number("m/wrong") == 1027 &&
              all.number("40") == 40 && all.number("1024") == -1 && all.number("m/Bad") == -1 && all.number("star") == -1 && all.number("") == -1,
          "the effects have the numbers after the disc's, by name");
    check(all.limit() == 1024, "  and are none of the game's before they are made");
    // (star: copies of 21, 20, 3 and 22; whole: of 20, 21, 22 and 3, each once though it is set off twice)
    check(all.build(prm, content, game.tools.problem) && all.limit() == 1028 + 4 + 4 && prm.size() == static_cast<std::size_t>(all.limit()) * kRecord,
          "sfx.prm is made longer");
    const std::uint8_t *star = disc(1025), *burst = disc(1024), *whole = disc(1026), *wrong = disc(1027);
    check(get_real(star) == 20 && get_real(star + 0x38) == 20 && get_real(star + 0x0C) == 8, "  its size is 250% of the other's, and the unused number is not");
    const std::uint8_t tinted[] = {200, 100, 0, 128, 100, 50, 0, 64, 0, 0, 0, 9, 255, 128, 0, 1};
    check(std::equal(tinted, tinted + 16, star + 0x80), "  its colours are the tint's, as light as the other's");
    check(std::abs(get_real(star + 0xD8) - 100) < 0.001F && std::abs(get_real(star + 0x104) - 1) < 0.001F && star[0xA6] == 4 &&
              get16(star + 0x118) == 1024,
          "  its fields are set, and it ends in another of the mod's");
    check(std::equal(star + 0xF4, star + 0xFD, before.data() + 7 * kRecord + 0xF4) && get16(star + 0xFE) == get16(before.data() + 7 * kRecord + 0xFE) &&
              get16(star + 0x100) == get16(before.data() + 3 * kRecord + 0x100) && star[0xFD] == before[3 * kRecord + 0xFD],
          "  the other's look, its like's way of moving");
    const std::uint8_t *of_21 = disc(get16(star + 0x10C)), *of_20 = disc(get16(of_21 + 0x10C)), *of_3 = disc(get16(of_21 + 0x110));
    check(get16(star + 0x10C) >= 1028 && get16(star + 0x10E) == -1 && get16(star + 0x110) == 1026, "  it sets off what it is given");
    check(get_real(of_21) == 55 && get_real(of_3) == 10 && get16(of_3 + 0x10C) == get16(of_21 + 0x10C) && get16(of_3 + 0x118) == get16(star + 0x10C),
          "  as copies of its own, of its size, that set off each other");
    check(get_real(of_20) == 52.5F && of_20[0xA6] == 9 && get_real(disc(get16(of_20 + 0xEC))) == 57.5F && of_21[0xA6] == before[21 * kRecord + 0xA6],
          "  a part has fields of its own, and what it sends out by its way of moving is a copy too");
    check(get_real(whole) == 12 && get16(whole + 0x10E) == get16(whole + 0x118) && get16(whole + 0x118) >= 1028 && get16(whole + 0x118) != get16(star + 0x10C),
          "  another of the same has others");
    check(burst[0x80] == 1 && burst[0x8F] == 16 && get16(burst + 0x118) == -1 && get16(burst + 0x10C) == -1, "  lists, none, and a list with one wrong left out");
    check(std::equal(wrong, wrong + kRecord, before.data() + kRecord), "  one with nothing right in it is its like");
    check(get_real(disc(40)) == 20.5F && std::equal(before.begin(), before.begin() + 40 * static_cast<std::ptrdiff_t>(kRecord), prm.begin()),
          "  a change is made, and to no other");
    for (const char *told : {"\"tint\"", "\"size\"", "\"times\"", "\"wings\"", "\"looks_like\"", "\"colours\"", "no such effect", "m/Bad", "m/far", "m/half",
                             "m/nothing", "\"1024\"", "\"42\"", "part \"23\"", "part \"21\"", "effect 41: \"parts\""}) {
        check(game.told(told), told);
    }
    Bytes magic_prm(Magics::kRows * std::size_t{0x110});
    check(content.magics().build(magic_prm, content, game.tools.write_name, game.tools.add_message, game.tools.problem), "magic with effects is made");
    const auto effect_of = [&](const char *name) { return get16(magic_prm.data() + static_cast<std::size_t>(content.magics().row(name)) * 0x110 + 0x100); };
    check(effect_of("m/bolt") == 1025 && effect_of("m/old") == 40 && effect_of("m/none") == 0, "  its effect by name or number");

    std::string trees = R"({"format": 1, "effects": {)";
    for (int i = 0; i < 1000; i++) {
        trees += (i > 0 ? "," : "") + std::string("\"t") + std::to_string(i) + R"(": {"like": 3})";
    }
    Game wood;
    Content woods;
    woods.add("w", trees + "}}", wood.tools);
    Bytes grown = before;
    check(woods.effects().build(grown, woods, wood.tools.problem) && woods.effects().limit() == PORT_CONTENT_EFFECT_ROOM &&
              grown.size() == PORT_CONTENT_EFFECT_ROOM * kRecord && wood.told("no room for more"),
          "what does not fit of what they set off stays the game's, and is told");

    Bytes short_file(100);
    check(!all.build(short_file, content, game.tools.problem) && short_file.size() == 100, "an sfx.prm not the disc's is left as it is");

    std::string many = R"({"format": 1, "effects": {)";
    for (int i = 0; i < Effects::kMost + 1; i++) {
        many += (i > 0 ? "," : "") + std::string("\"e") + std::to_string(10000 + i) + R"(": {"like": 1})";
    }
    Game crowded;
    Content full;
    full.add("n", many + "}}", crowded.tools);
    check(full.effects().number("n/e13071") == PORT_CONTENT_EFFECT_ROOM - 1 && full.effects().number("n/e13072") == -1 && crowded.told("room"),
          "effects past the game's room are told");
}

int main() {
    items_are_made();
    creatures();
    magic();
    effects();
    changes_and_shops();
    models();
    what_is_wrong();
    thousands();
    std::printf("%d of %d checks failed\n", failed, checks);
    return failed != 0;
}
