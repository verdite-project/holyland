// Every mod's content.json together (port/content.h has the format): the numbers its items get, and the game's item
// tables made longer by them. No files and no game here: the tables' bytes go in and come out. One thread at a time.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "cJSON.h"
#include "creatures.hpp"
#include "effects.hpp"
#include "magics.hpp"
#include "param_fields.hpp"
#include "port/content.h"

namespace port::content {

using Bytes = std::vector<std::uint8_t>;

// A model a mod gives an item
struct ModelOfItem {
    std::string mod, path;
    int like;        // the game's item the one with it is like
    int like_number; // and the number in the names of that one's files
    int number;      // the number in the names of its own
};

// What the tables are made with
struct Tools {
    // the number the game will have a text (UTF-8) by, 0: no room
    std::function<int(const char *text)> add_message;
    // an item's name as the game writes it, its end mark and the rest of the room filled: into `room` bytes
    WriteName write_name;
    // an item's model made into the game's files, under a new number; "" when done, else what is wrong with it
    std::function<std::string(const ModelOfItem &model)> make_model;
    std::function<void(const std::string &line)> problem; // something left out, and why
    // two mods change one field of one of the game's items: the later mod's is used ("item 6's hp_heal"); may be empty
    std::function<void(const std::string &earlier_mod, const std::string &later_mod, const std::string &what)> overlap;
};

class Content final : public Names {
public:
    // One mod's file, the mods in their order; false, and a problem told, when it is none of ours
    bool add(const std::string &mod, std::string_view json, const Tools &tools);

    bool empty() const { return mods_.empty(); }

    // Once all are in: gives the items their numbers and makes the tables, in ParamTable's order, longer
    void build(std::array<Bytes, 4> &tables, const Tools &tools);

    int limit() const { return PORT_CONTENT_DISC_ITEMS + static_cast<int>(items_.size()); }
    int like(int item) const;
    int text(int item) const;
    const char *name(int item) const;
    // "<mod>/<path in its folder>" of its script (content.json's "behaviour"), nullptr: none
    const char *behaviour(int item) const;
    int number(std::string_view name) const override;
    int magic(std::string_view name) const override;
    int effect(std::string_view name) const override;
    const std::vector<PortShopLine> &shop_lines() const { return shop_lines_; }
    // The mods' kinds of creature, read as their files were added
    Creatures &creatures() { return creatures_; }
    const Creatures &creatures() const { return creatures_; }
    // The mods' magic, likewise
    Magics &magics() { return magics_; }
    const Magics &magics() const { return magics_; }
    // and their effects
    Effects &effects() { return effects_; }
    const Effects &effects() const { return effects_; }

private:
    struct Delete {
        void operator()(cJSON *item) const { cJSON_Delete(item); }
    };
    struct Mod {
        std::string id;
        std::unique_ptr<cJSON, Delete> root;
    };
    struct Item {
        std::string name; // "<mod>/<name>"
        std::size_t mod;
        const cJSON *json;
        int like;
        int text = 0;
    };

    void number_items(const Tools &tools);
    void make_item(int number, std::array<Bytes, 4> &tables, const Tools &tools);
    void change_items(const Mod &mod, std::array<Bytes, 4> &tables, const Tools &tools);
    void set_fields(const Mod &mod, const std::string &what, const cJSON *json, int item, int like,
                    std::array<Bytes, 4> &tables, const Tools &tools) const;
    void set_model(const Mod &mod, const std::string &what, const cJSON *json, int item, int like,
                   std::array<Bytes, 4> &tables, const Tools &tools);
    void read_shops(const Mod &mod, const Tools &tools);
    void set_behaviour(const Mod &mod, const std::string &what, const cJSON *json, int item, const Tools &tools);

    std::vector<Mod> mods_;
    std::vector<Item> items_; // [0] is item 380
    std::map<std::string, int, std::less<>> numbers_;
    std::vector<PortShopLine> shop_lines_;
    int models_ = 0; // made so far
    std::map<int, std::string> behaviours_; // item -> "<mod>/<path>"
    std::map<std::pair<int, std::string>, std::string> changed_by_; // the game's item and field -> the last mod to change it
    Creatures creatures_;
    Magics magics_;
    Effects effects_;
};

} // namespace port::content
