// A map's script (decomp: script/script.c) as text, and the text made into a script. A script of the disc's maps turned
// into text and back is the same byte for byte. No disc, no globals. Any thread.
//
//     script 12                      # scripts are known by number: an object's "use_script", an item's "pickup_script"...
//         take_player_control
//         show_message_box 1 520 0   # a command waits until it is done before the next one starts
//         local.s32[0] = player.f32[0x250] * 2 + 1       # worked out from left to right
//         if local.s32[0] > 3 and shared.s32[4] == 0 else skip
//         get_item_count 23 >local.s32[4]                 # ">": the command's answer goes there
//         together                   # these commands start at once...
//         wait 30
//         shake_camera 1.5 20
//         start                      # ...and here they are waited for
//     skip:
//         give_player_control
//         jump skip
//     end
//
// Script 32767 starts by itself when the player comes into the map. "if" goes on when what it asks holds, else to its
// label; it joins up to 32 questions, all with "and" or all with "or". Numbers with a point are floats.
// Variables: local (the script's own, 0x200 bytes), shared (all the map's scripts', cleared with the map, 0x400),
// game0 to game63 (script_game_var_blocks; "player" is game2, "items" game4, "map_flags" game10, "story_flags" game11);
// then the type (s8 u8 s16 u16 s32 u32 f32), and where, in bytes.
// In a map of a mod's own also: here.u8[0] to here.u8[63], the map's own place in "map_flags", kept in the saves; and
// text in quotes where a message's number goes: show_message_box "It is locked.\nBy whom?" 1 1; and a mod's item by its
// name: add_item my-mod/iron_key 1
// Commands are named as in the decomp (script/script_tables.c: ScriptCmd_Wait is "wait"); "command 44" is one without a
// name.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "map_contents.hpp"

namespace port::map {

// What a script of a mod's own map can say besides
struct OwnMapWords {
    int map = 0;                                       // "here" is its flags
    std::function<int(const std::string &)> message;   // the number the game will have the text by, 0: there is no room
    std::function<int(const std::string &)> item = nullptr;      // a mod's item by its name, -1: there is none
};

// nullopt with *error: what is wrong, starting with the line's number. own: null for a script that is not a mod's own map's
std::optional<Blob> script_from_text(std::string_view text, std::string *error, const OwnMapWords *own = nullptr);
// nullopt with *error: not a script that can be read to its end
std::optional<std::string> script_to_text(std::span<const std::uint8_t> script, std::string *error);

} // namespace port::map
