// The mods' own sounds (mod_sounds.hpp). What decodes and mixes them belongs to the sound output's lock: its thread is SDL's when
// there is a sound device.
#include "mod_sounds.hpp"

#include <algorithm>
#include <climits>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <file_sounds.hpp>

extern "C" {
#include "port/audio.h"
#include "port/mods.h"
}
#include "scripts_project.hpp"

namespace port::verdot {
namespace {

namespace fs = std::filesystem;
using Args = std::span<const PortVerdotValue>;

constexpr int kFullLevel = 0x80; // of the game's own music
constexpr float kOptionFull = 127.0F;

std::string last_problem; // what a function says stays good until the next call

struct Mixer {
    ::verdot::FileSounds files{PORT_AUDIO_RATE_HZ};
    float sounds_volume = 1.0F, music_volume = 1.0F;
};
std::optional<Mixer> made; // from the first sound asked for on; under the sound output's lock

class OutputLock {
public:
    OutputLock() { port_audio_lock(); }
    ~OutputLock() { port_audio_unlock(); }
    OutputLock(const OutputLock &) = delete;
    OutputLock &operator=(const OutputLock &) = delete;
};

// (the thread the sound is made on, which has the lock)
void mix(int16_t *samples, int frames) {
    made->files.mix({samples, static_cast<std::size_t>(frames) * 2}, made->sounds_volume, made->music_volume);
}

// `what` with the sounds, under the lock
template <typename What>
auto with_sounds(What what) {
    const OutputLock lock;
    if (!made) {
        made.emplace();
        port_audio_set_file_mixer(mix);
    }
    return what(made->files);
}

const char *problem_with(std::string_view file, std::string_view problem) {
    last_problem = "\"" + std::string(file) + "\": " + std::string(problem);
    return last_problem.c_str();
}

// Nothing outside the mod's folder, whatever the path says
bool is_path_within(std::string_view path) {
    return !path.empty() && path.front() != '/' && path.find_first_of("\\:") == path.npos && path.find("..") == path.npos;
}

// "my-mod/sounds/bell.ogg", of a mod that is on; nothing when there is no such file
std::optional<std::vector<std::byte>> bytes_of(std::string_view file) {
    const std::size_t cut = file.find('/');
    const std::string path(cut == std::string_view::npos ? "" : file.substr(cut + 1));
    const PortMod *mod = port_mods_by_id(std::string(file.substr(0, cut)).c_str());
    if (mod == nullptr || !mod->on || !is_path_within(path)) {
        return std::nullopt;
    }
    const fs::path at = utf8_path(mod->folder) / utf8_path(path.c_str());
    std::error_code error;
    const std::uintmax_t size = fs::file_size(at, error);
    if (error || size > ::verdot::kMostSoundBytes) {
        return std::nullopt;
    }
    std::vector<std::byte> out(static_cast<std::size_t>(size));
    std::ifstream in(at, std::ios::binary);
    if (!in.read(reinterpret_cast<char *>(out.data()), static_cast<std::streamsize>(out.size()))) {
        return std::nullopt;
    }
    return out;
}

std::optional<float> number(Args args, std::size_t at) {
    if (at >= args.size() || (args[at].type != PORT_VERDOT_INT && args[at].type != PORT_VERDOT_FLOAT)) {
        return std::nullopt;
    }
    const float value = args[at].type == PORT_VERDOT_INT ? static_cast<float>(args[at].number) : static_cast<float>(args[at].real);
    return value >= 0.0F ? std::optional(value) : std::nullopt; // (also not for what is no number)
}

// A sound's number; 0, which none has, for anything else
int sound(Args args) {
    const bool good = !args.empty() && args[0].type == PORT_VERDOT_INT && args[0].number > 0 && args[0].number <= INT_MAX;
    return good ? static_cast<int>(args[0].number) : 0;
}

void answer(PortVerdotValue *result, bool yes) {
    result->type = PORT_VERDOT_BOOL;
    result->number = yes ? 1 : 0;
}

// (file, loudness) -> the sound's number
const char *play_file(const PortVerdotValue *given, int count, PortVerdotValue *result) {
    const Args args(given, static_cast<std::size_t>(count));
    const std::optional<float> loudness = number(args, 1);
    if (args.empty() || args[0].type != PORT_VERDOT_TEXT || !loudness) {
        return "it takes a file of a mod's and a loudness, 0 or more";
    }
    std::optional<std::vector<std::byte>> file = bytes_of(args[0].text);
    if (!file) {
        return problem_with(args[0].text, "there is no such file of a mod that is on, or it is too large");
    }
    std::string problem;
    const int playing = with_sounds([&](::verdot::FileSounds &files) { return files.play(std::move(*file), {*loudness, *loudness}, problem); });
    if (playing == 0) {
        return problem_with(args[0].text, problem);
    }
    result->type = PORT_VERDOT_INT;
    result->number = playing;
    return nullptr;
}

// (sound, loudness)
const char *set_file_loudness(const PortVerdotValue *given, int count, PortVerdotValue *result) {
    (void)result;
    const Args args(given, static_cast<std::size_t>(count));
    const std::optional<float> loudness = number(args, 1);
    if (!loudness) {
        return "it takes a sound and a loudness, 0 or more";
    }
    with_sounds([&](::verdot::FileSounds &files) { files.set_loudness(sound(args), {*loudness, *loudness}); });
    return nullptr;
}

// (sound, its place, how far it is heard, loudness, the listener's place, their heading)
const char *place_file(const PortVerdotValue *given, int count, PortVerdotValue *result) {
    (void)result;
    const Args args(given, static_cast<std::size_t>(count));
    const std::optional<float> reach = number(args, 2), loudness = number(args, 3);
    if (args.size() != 6 || args[1].type != PORT_VERDOT_VECTOR3 || !reach || !loudness || args[4].type != PORT_VERDOT_VECTOR3 ||
        args[5].type != PORT_VERDOT_FLOAT) {
        return "it takes a sound, a place, a reach, a loudness, and the listener's place and heading";
    }
    const auto place = [](const PortVerdotValue &value) { return ::verdot::Place{value.vector[0], value.vector[1], value.vector[2]}; };
    const ::verdot::Loudness heard = ::verdot::heard_from(place(args[1]), {place(args[4]), static_cast<float>(args[5].real)}, *reach, *loudness);
    with_sounds([&](::verdot::FileSounds &files) { files.set_loudness(sound(args), heard); });
    return nullptr;
}

const char *stop_file(const PortVerdotValue *given, int count, PortVerdotValue *result) {
    (void)result;
    with_sounds([&](::verdot::FileSounds &files) { files.stop(sound({given, static_cast<std::size_t>(count)})); });
    return nullptr;
}

const char *is_file_heard(const PortVerdotValue *given, int count, PortVerdotValue *result) {
    answer(result, with_sounds([&](::verdot::FileSounds &files) { return files.is_heard(sound({given, static_cast<std::size_t>(count)})); }));
    return nullptr;
}

// (file, loudness, seconds to fade in) -> whether it plays
const char *play_music_file(const PortVerdotValue *given, int count, PortVerdotValue *result) {
    const Args args(given, static_cast<std::size_t>(count));
    const std::optional<float> loudness = number(args, 1), fade_s = number(args, 2);
    answer(result, false);
    if (args.empty() || args[0].type != PORT_VERDOT_TEXT || !loudness || !fade_s) {
        return "it takes a file of a mod's, a loudness and the seconds to fade, 0 or more";
    }
    std::optional<std::vector<std::byte>> file = bytes_of(args[0].text);
    if (!file) {
        return problem_with(args[0].text, "there is no such file of a mod that is on, or it is too large");
    }
    std::string problem;
    const bool plays = with_sounds([&](::verdot::FileSounds &files) {
        if (!files.play_music(std::move(*file), *loudness, *fade_s, problem)) {
            return false;
        }
        port_audio_fade_music(0, *fade_s);
        return true;
    });
    if (!plays) {
        return problem_with(args[0].text, problem);
    }
    answer(result, true);
    return nullptr;
}

const char *stop_music(const PortVerdotValue *given, int count, PortVerdotValue *result) {
    (void)result;
    const std::optional<float> fade_s = number({given, static_cast<std::size_t>(count)}, 0);
    if (!fade_s) {
        return "it takes the seconds to fade, 0 or more";
    }
    with_sounds([&](::verdot::FileSounds &files) {
        if (files.is_music_heard()) {
            files.stop_music(*fade_s);
            port_audio_fade_music(kFullLevel, *fade_s);
        }
    });
    return nullptr;
}

constexpr PortVerdotFunction kFunctions[] = {
    {"play_file", play_file},
    {"set_file_loudness", set_file_loudness},
    {"place_file", place_file},
    {"stop_file", stop_file},
    {"is_file_heard", is_file_heard},
    {"play_music_file", play_music_file},
    {"stop_music", stop_music},
};

} // namespace

const std::span<const PortVerdotFunction> kSoundFunctions{kFunctions};

void stop_mod_sounds() {
    const OutputLock lock;
    if (made) {
        made->files.stop_all();
        port_audio_fade_music(kFullLevel, 0.0F);
    }
}

extern "C" void port_verdot_set_volumes(int sounds, int music) {
    const OutputLock lock;
    if (made) {
        made->sounds_volume = static_cast<float>(sounds) / kOptionFull;
        made->music_volume = static_cast<float>(music) / kOptionFull;
    }
}

} // namespace port::verdot
