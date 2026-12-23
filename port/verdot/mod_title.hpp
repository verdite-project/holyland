// A mod's title inside the program (port/include/port/mod_title.h is the game's side of it).
#pragma once

#include <string>

namespace port::verdot {

struct ModTitleMusic {
    std::string file;      // "my-mod/music/title.ogg"; "": the disc's
    float loudness = 1.0F; // 1 as the file has it
};

// It does not change after port_mod_title_open
const ModTitleMusic &mod_title_music();

} // namespace port::verdot
