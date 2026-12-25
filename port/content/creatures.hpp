// The creatures mods add and change (content.json's "creatures" and "creature_changes", port/content.h): the kinds'
// numbers, after the disc's 256, and param/chr.prm made longer by them. No files and no game here: the file's bytes go
// in and come out. One thread at a time.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "cJSON.h"
#include "param_fields.hpp"

namespace port::content {

using Bytes = std::vector<std::uint8_t>;
using Problem = std::function<void(const std::string &line)>;

// A body a mod gives a kind of creature: a glTF file made into the game's (port/map_file/creature_gltf.hpp)
struct BodyOfCreature {
    std::string mod, path;
    int like_file;   // the number in the name of its like's file, chr/cNNNN.chr
    int number;      // and in its own's
    std::size_t room; // what the game has for the file: 0x80000, 0x100000 for a kind of two blocks
};
// Makes it; "" when done, else what is wrong with it. *motions: its motions' names, in the game's order.
using MakeBody = std::function<std::string(const BodyOfCreature &body, std::vector<std::string> *motions)>;

class Creatures final {
public:
    static constexpr int kDiscKinds = 256;
    static constexpr std::size_t kRoom = 0x80000; // the game's for the whole file (character_params)

    // One mod's: its root's "creatures" and "creature_changes", kept to build with; what is wrong told
    void add(const std::string &mod, const cJSON *root, const Problem &problem);

    bool empty() const { return kinds_.empty() && changes_.empty(); }

    // chr.prm as the game will read it: the changes made, the mods' kinds after the disc's (each a copy of the kind it
    // is like, then its fields, then its body when it has one, and its actions' motions), and what follows the disc's
    // records moved after them, the records' offsets into it moved too. False, with the file left as it was, when it is
    // not the disc's or will not fit in the game's room.
    bool build(Bytes &chr_prm, const Names &items, const MakeBody &make_body, const Problem &problem);

    static constexpr int kFirstBodyFile = 2000; // chr/cNNNN.chr: from here on the files are made from mods' bodies

    int limit() const { return kDiscKinds + static_cast<int>(kinds_.size()); } // one past the last kind
    int number(std::string_view name) const; // "<mod>/<name>"; -1: there is none
    const char *name(int kind) const;        // nullptr: one of the disc's
    const char *behaviour(int kind) const;   // "<mod>/<path in its folder>" of its script, nullptr: none

private:
    struct Kind {
        std::string name, mod, behaviour;
        const cJSON *json; // (kept alive by the mod's root, which Content holds)
        int like;
    };
    struct Change {
        std::string mod;
        int kind;
        const cJSON *json;
    };

    // (`items`' names, or the mod's own without "<mod>/")
    void set_fields(const std::string &what, const std::string &mod, const cJSON *json, const Names &items,
                    std::uint8_t *record, const Problem &problem) const;
    // "model" made the kind's file, and "actions" set to its motions
    void set_body(const Kind &kind, std::uint8_t *record, const MakeBody &make_body, const Problem &problem);
    // "melee" or "ranged": the kind's attack records of `attacks`, from content.json's list
    static void set_attacks(const std::string &what, const AttackRecords &attacks, const cJSON *list, const Names &names,
                            std::span<std::uint8_t> record, const Problem &problem);
    // "thinks": its entity type the one whose think is its behaviour's
    static void set_mind(const std::string &what, const cJSON *json, std::uint8_t *record, const Problem &problem);

    std::vector<Kind> kinds_;
    std::vector<Change> changes_;
    std::map<std::string, int, std::less<>> numbers_;
    std::map<int, std::string> behaviours_; // a changed disc kind's
    int bodies_ = 0;                        // made so far
};

} // namespace port::content
