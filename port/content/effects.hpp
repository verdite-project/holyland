// The effects mods add and change (content.json's "effects" and "effect_changes", port/content.h): records of param/sfx.prm, what a
// magic looks like and how it flies. One of the game's is seldom alone: a fire ball is a beginning that sets off a ball, which sets off its
// tail and its burst, each a record. A mod's has copies of its own of all of them. They go after the disc's, for which the file is made
// longer. No files and no game here: the file's bytes go in and come out. One thread at a time.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "cJSON.h"
#include "magics.hpp"
#include "param_fields.hpp"
#include "port/content.h"

namespace port::content {

class Effects final {
public:
    static constexpr int kDisc = PORT_CONTENT_DISC_EFFECTS;
    static constexpr int kMost = PORT_CONTENT_EFFECT_ROOM - kDisc;

    // One mod's: its root's "effects" and "effect_changes", kept to build with; what is wrong told
    void add(const std::string &mod, const cJSON *root, const Problem &problem);

    bool empty() const { return effects_.empty() && changes_.empty(); }

    // sfx.prm as the game will read it: the changes made, then the mods' records, each a copy of the one it is like, then its fields,
    // then the copies of what they set off. False, with the file left as it was and no effects of the mods', when it is not the disc's.
    bool build(Bytes &sfx_prm, const Names &names, const Problem &problem);

    int number(std::string_view name) const; // "<mod>/<name>", or one of the game's by number; -1: there is none
    int limit() const { return limit_; } // one past the last; kDisc until they are built

private:
    struct Effect {
        std::string name, mod;
        const cJSON *json; // (kept alive by the mod's root, which Content holds)
        int like;
    };
    struct Change {
        std::string mod;
        int number;
        const cJSON *json;
    };

    std::vector<Effect> effects_; // [0] is effect kDisc
    std::vector<Change> changes_;
    std::map<std::string, int, std::less<>> numbers_;
    int limit_ = kDisc;
};

} // namespace port::content
