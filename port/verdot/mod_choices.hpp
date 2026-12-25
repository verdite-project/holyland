// What the player chose for a mod (its mod.json's "settings" and "keys"), as its scripts ask: the program's part of what they may
// ask (port/include/port/verdot.h). The game's thread.
#pragma once

#include <functional>
#include <span>
#include <string>

#include "port/verdot.h"
#include "scripts_project.hpp"

namespace port::verdot {

extern const std::span<const PortVerdotFunction> kChoiceFunctions;

// Tells `pressed` of each key of the mods' pressed since the last call: (the mod's id, the key's name)
void take_key_presses(std::span<const ModFolder> mods, const std::function<void(const std::string &, const std::string &)> &pressed);

} // namespace port::verdot
