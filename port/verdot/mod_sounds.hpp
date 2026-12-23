// Sounds and music from the mods' own files, .ogg and .wav, as their scripts and stories ask for them (docs/port/MOD_SCRIPTS.md): the
// program's part of what they may ask (port/include/port/verdot.h). Mixed into the sound output (port/include/port/audio.h,
// port_audio_set_file_mixer) at the game's volume options; the game's own music fades out while a mod's is heard. The game's thread.
#pragma once

#include <span>

#include "port/verdot.h"

namespace port::verdot {

extern const std::span<const PortVerdotFunction> kSoundFunctions;

// Another game begins or is loaded: nothing of the one before goes on
void stop_mod_sounds();

} // namespace port::verdot
