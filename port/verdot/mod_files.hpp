// The files in the folders of the mods that are on. Reads only the mod list, which does not change while the game runs.
#pragma once

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace port::verdot {

// "my-mod/sounds/bell.ogg", of a mod that is on; nothing when there is no such file, it is larger, or the path leads out of the folder
std::optional<std::vector<std::byte>> bytes_of_mod_file(std::string_view file, std::size_t most_bytes);

} // namespace port::verdot
