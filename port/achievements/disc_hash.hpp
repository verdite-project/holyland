// The site's hash of a PS2 disc, how it knows the game: the MD5 of the boot program's name and its contents
// (rcheevos' rc_hash_ps2, which reads disc files of its own; the port has the disc open already).
#pragma once

#include <string>

namespace port::achievements {

// (the game's thread, after port_disc_open) 32 hex digits, or "" when the disc names no program or it cannot be read
std::string played_disc_hash();

} // namespace port::achievements
