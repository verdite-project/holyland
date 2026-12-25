#include "content_open.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

#include "content.hpp"
#include "creature_body_files.hpp"
#include "item_model_files.hpp"

namespace {

using namespace port::content;

struct Open {
    Content content;
    int problems = 0;
};

Open &open() {
    static Open all;
    return all;
}

void tell(const std::string &line) {
    std::fprintf(stderr, "[mods] %s\n", line.c_str());
    open().problems++;
}

constexpr ParamTable kTables[] = {ParamTable::name, ParamTable::carried, ParamTable::weapon, ParamTable::worn};

Bytes read_member(const ContentGame &game, const char *name) {
    std::uint32_t size = 0;
    const std::unique_ptr<unsigned char, decltype(&std::free)> data(game.read_member(name, &size), std::free);
    return data != nullptr ? Bytes(data.get(), data.get() + size) : Bytes();
}

Archive archive_of(const ContentGame &game) {
    return {
        [&game](const std::string &name) { return read_member(game, name.c_str()); },
        [&game](const std::string &name, const Bytes &data) {
            return game.add_member(name.c_str(), data.data(), static_cast<std::uint32_t>(data.size())) != 0;
        },
    };
}

std::string make_model(const ContentGame &game, const ModelOfItem &model) {
    std::size_t size = 0;
    const std::unique_ptr<unsigned char, decltype(&std::free)> glb(game.read_mod_file(model.mod.c_str(), model.path.c_str(), &size), std::free);
    if (glb == nullptr) {
        return "there is no such file in the mod, or it cannot be read";
    }
    return make_item_model_files({glb.get(), size}, model, archive_of(game));
}

std::string make_body(const ContentGame &game, const BodyOfCreature &body, std::vector<std::string> *motions) {
    std::size_t size = 0;
    const std::unique_ptr<unsigned char, decltype(&std::free)> glb(game.read_mod_file(body.mod.c_str(), body.path.c_str(), &size), std::free);
    if (glb == nullptr) {
        return "there is no such file in the mod, or it cannot be read";
    }
    return make_creature_file({glb.get(), size}, body, archive_of(game), motions);
}

bool read_tables(const ContentGame &game, std::array<Bytes, 4> &tables) {
    for (const ParamTable table : kTables) {
        Bytes bytes = read_member(game, table_info(table).member);
        if (bytes.empty()) {
            return false;
        }
        tables[static_cast<std::size_t>(table)] = std::move(bytes);
    }
    return true;
}

// param/chr.prm with the mods' kinds of creature, when they have any
void build_creatures(const ContentGame &game, Content &content) {
    Creatures &creatures = content.creatures();
    if (creatures.empty()) {
        return;
    }
    Bytes chr_prm = read_member(game, "param/chr.prm");
    const MakeBody bodies = [&game](const BodyOfCreature &body, std::vector<std::string> *motions) { return make_body(game, body, motions); };
    if (!creatures.build(chr_prm, content, bodies, tell)) {
        return;
    }
    if (!game.replace_member("param/chr.prm", chr_prm.data(), static_cast<std::uint32_t>(chr_prm.size()))) {
        tell("param/chr.prm could not be replaced: the mods' creatures are not right");
        return;
    }
    std::fprintf(stderr, "[mods] %d kinds of creature added to the game's\n", creatures.limit() - Creatures::kDiscKinds);
}

// param/magic.prm with the mods' magic, when they have any
void build_magic(const ContentGame &game, Content &content) {
    Magics &magics = content.magics();
    if (magics.empty()) {
        return;
    }
    Bytes magic_prm = read_member(game, "param/magic.prm");
    if (!magics.build(magic_prm, content, game.write_name, game.add_message, tell)) {
        return;
    }
    if (!game.replace_member("param/magic.prm", magic_prm.data(), static_cast<std::uint32_t>(magic_prm.size()))) {
        tell("param/magic.prm could not be replaced: the mods' magic is not right");
        return;
    }
    int added = 0;
    for (int row = 0; row < magics.limit(); row++) {
        added += magics.name(row) != nullptr;
    }
    std::fprintf(stderr, "[mods] %d magic added to the game's\n", added);
}

// param/sfx.prm with the mods' effects, when they have any
void build_effects(const ContentGame &game, Content &content) {
    Effects &effects = content.effects();
    if (effects.empty()) {
        return;
    }
    Bytes sfx_prm = read_member(game, "param/sfx.prm");
    if (!effects.build(sfx_prm, content, tell)) {
        return;
    }
    if (!game.replace_member("param/sfx.prm", sfx_prm.data(), static_cast<std::uint32_t>(sfx_prm.size()))) {
        tell("param/sfx.prm could not be replaced: the mods' effects are not right");
        return;
    }
    std::fprintf(stderr, "[mods] %d effects added to the game's, with all they set off\n", effects.limit() - Effects::kDisc);
}

} // namespace

int content_add(const char *mod, const char *json, size_t size) {
    return open().content.add(mod, {json, size}, Tools{{}, {}, {}, tell, {}}) ? 1 : 0;
}

int content_build(const ContentGame *game) {
    Open &all = open();
    if (all.content.empty()) {
        return all.problems;
    }
    std::array<Bytes, 4> tables;
    if (!read_tables(*game, tables)) {
        tell("content.json is left out: the disc's item tables could not be read");
        return all.problems;
    }
    const auto overlap = [game](const std::string &earlier, const std::string &later, const std::string &what) {
        game->overlap(earlier.c_str(), later.c_str(), what.c_str());
    };
    all.content.build(tables, Tools{game->add_message, game->write_name,
                                    [game](const ModelOfItem &model) { return make_model(*game, model); }, tell, overlap});
    for (const ParamTable table : kTables) {
        const Bytes &bytes = tables[static_cast<std::size_t>(table)];
        if (!game->replace_member(table_info(table).member, bytes.data(), static_cast<std::uint32_t>(bytes.size()))) {
            tell(std::string(table_info(table).member) + " could not be replaced: the mods' items are not right");
        }
    }
    std::fprintf(stderr, "[mods] %d items added to the game's\n", all.content.limit() - PORT_CONTENT_DISC_ITEMS);
    build_creatures(*game, all.content);
    build_magic(*game, all.content);
    build_effects(*game, all.content);
    return all.problems;
}

int port_content_item_limit(void) {
    return open().content.limit();
}

int port_content_item_like(int item) {
    return open().content.like(item);
}

int port_content_item_text(int item) {
    return open().content.text(item);
}

const char *port_content_item_name(int item) {
    return open().content.name(item);
}

const char *port_content_item_behaviour(int item) {
    return open().content.behaviour(item);
}

int port_content_item_number(const char *name) {
    return open().content.number(name);
}

int port_content_creature_limit(void) {
    return open().content.creatures().limit();
}

const char *port_content_creature_name(int kind) {
    return open().content.creatures().name(kind);
}

const char *port_content_creature_behaviour(int kind) {
    return open().content.creatures().behaviour(kind);
}

int port_content_creature_number(const char *name) {
    return open().content.creatures().number(name);
}

int port_content_magic_row(const char *name) {
    return open().content.magics().row(name);
}

const char *port_content_magic_name(int row) {
    return open().content.magics().name(row);
}

int port_content_magic_like(int row) {
    return open().content.magics().like(row);
}

int port_content_magic_text(int row) {
    return open().content.magics().text(row);
}

const char *port_content_magic_behaviour(int row) {
    return open().content.magics().behaviour(row);
}

int port_content_magic_limit(void) {
    return open().content.magics().limit();
}

int port_content_effect_limit(void) {
    return open().content.effects().limit();
}

int port_content_effect_number(const char *name) {
    return open().content.effects().number(name);
}

int port_content_shop_lines(const PortShopLine **lines) {
    const auto &all = open().content.shop_lines();
    *lines = all.data();
    return static_cast<int>(all.size());
}
