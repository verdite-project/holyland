// The mod section of a save (port/mod_save.h has the format) as a thing to read and change: names in, names out, and
// what it does not know kept. No files, no game, no state of its own: any thread, one at a time for one section.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "cJSON.h"
#include "port/mod_save.h"

namespace port::saves {

struct ModName {
    std::string id, name, version;
};

struct ModPlace {
    std::string map; // "<mod>/<map>"
    float position[3];
    float rotation[3];
};

struct LyingItem {
    std::string map, item; // "<mod>/<name>", or a number: the disc's
    int trigger;           // -1: dropped
    std::uint8_t record[PORT_MOD_SAVE_RECORD];
};

class ModSection {
public:
    static constexpr std::uint32_t kVersion = 1;
    static constexpr std::size_t kMostUnpacked = 64u << 20;

    ModSection();
    static std::optional<ModSection> read(std::span<const std::uint8_t> bytes); // nullopt: damaged, or another version's
    std::vector<std::uint8_t> bytes() const;                                    // empty: could not be made
    ModSection copy() const;

    bool empty() const; // nothing of any mod's
    std::vector<ModName> mods() const;
    void set_mod(const ModName &mod);

    // what a map had and its number then, when the section has it
    std::optional<PortModMapState> map(const std::string &name) const;
    void set_map(const std::string &name, int number, const PortModMapState &state);
    // the maps in play when it was made, each with its number then: "<name>=<number>", sorted
    std::vector<std::string> numbers() const;
    void forget_numbers(); // a save about to be written: no map is in play until set_map says so

    std::string item_numbers() const; // "" none
    void set_item_numbers(const std::string &hash);

    std::optional<PortModItemState> item(const std::string &name) const;
    void set_item(const std::string &name, const PortModItemState *state); // nullptr: no entry

    std::string held(PortModHeld where) const; // "" nothing
    void set_held(PortModHeld where, const std::string &item);
    void forget_held();

    bool knows_magic(const std::string &name) const;
    void learn_magic(const std::string &name);
    void forget_magic(const std::string &name);

    std::vector<LyingItem> lying() const;
    void set_lying(const std::vector<LyingItem> &lying);

    // the mods' scripts' saves, {"<mod>": {...}} as JSON text; "" none
    std::string scripts() const;
    void set_scripts(const std::string &json); // "" or not an object: none

    void forget_idle_mods(); // those it has nothing of now

    std::optional<ModPlace> place() const;
    void set_place(const ModPlace *place); // nullptr: the image's

private:
    struct Delete {
        void operator()(cJSON *item) const { cJSON_Delete(item); }
    };
    explicit ModSection(cJSON *root) : root_(root) {}
    cJSON *object(const char *name); // the member, made when it is not there
    bool has_things_of(const std::string &mod) const;
    std::unique_ptr<cJSON, Delete> root_;
};

} // namespace port::saves
