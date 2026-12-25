// The magic mods add and change (content.json's "magic" and "magic_changes", port/content.h): rows of param/magic.prm.
// A mod's magic goes in one of the rows the disc leaves doing nothing, which nothing of the game's names (free_rows), then
// in rows after the disc's, for which the file is made longer; a mod's weapon or script casts it. The spells the player learns
// (rows 1 to 90) may be changed, not added to. No files and no game here: the file's bytes go in and come out. One
// thread at a time.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "cJSON.h"
#include "param_fields.hpp"
#include "port/content.h"

namespace port::content {

using Bytes = std::vector<std::uint8_t>;
using Problem = std::function<void(const std::string &line)>;
// the number the game will have a text (UTF-8) by, 0: no room
using AddMessage = std::function<int(const char *text)>;
// a name as the game writes it, its end mark and the rest of the room filled: into `room` bytes
using WriteName = std::function<void(const char *name, std::uint8_t *to, std::size_t room)>;

class Magics final {
public:
    static constexpr int kRows = PORT_CONTENT_DISC_MAGIC;
    static std::span<const int> free_rows(); // the disc's a mod's magic may have, in the order they are given
    static int most();                       // how many the mods may add

    // One mod's: its root's "magic" and "magic_changes", kept to build with; what is wrong told
    void add(const std::string &mod, const cJSON *root, const Problem &problem);

    bool empty() const { return magics_.empty() && changes_.empty(); }

    // magic.prm as the game will read it: the changes made, then the mods' rows, each a copy of the row it is like, then
    // its name and fields. False, with the file left as it was, when it is not the disc's.
    bool build(Bytes &magic_prm, const Names &names, const WriteName &write_name, const AddMessage &add_message, const Problem &problem);

    int row(std::string_view name) const;  // "<mod>/<name>", or one of the game's by number; -1: there is none
    int limit() const;                     // one past the last row there is
    const char *name(int row) const;       // "<mod>/<name>" of a mod's, nullptr: not one
    int like(int row) const;               // the game's row a mod's is like, -1: not a mod's
    int text(int row) const;               // the message that describes a mod's, 0: it gave none
    const char *behaviour(int row) const;  // "<mod>/<path in its folder>" of its script, nullptr: none

private:
    struct Magic {
        std::string name, mod, behaviour;
        const cJSON *json; // (kept alive by the mod's root, which Content holds)
        int like;
        int text = 0;
    };
    struct Change {
        std::string mod;
        int row;
        const cJSON *json;
    };

    static int row_of(std::size_t index); // of magics_
    const Magic *magic(int row) const;    // a mod's, nullptr: not one

    std::vector<Magic> magics_;
    std::vector<Change> changes_;
    std::map<std::string, int, std::less<>> rows_;
    std::map<int, std::string> behaviours_; // a changed row's
};

} // namespace port::content
