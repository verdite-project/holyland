// The opening movie's voice from another disc (port/include/port/opening_voice.h)
#include "port/opening_voice.h"

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>

#include "port/disc_file.hpp"
#include "port/disc_list.hpp"

extern "C" {
#include "libmpeg.h"
#include "port/audio.h"
#include "port/data_dir.h"
#include "port/opening_subtitles.h"
#include "port/own_text.h"
#include "port/platform.h"
#include "port/settings.h"
}

namespace {

namespace fs = std::filesystem;

const char OPENING[] = "\\DATA\\KF4OP.PSS";

const int NOT_PLAYING = -1;
std::atomic<int> voice_playing{NOT_PLAYING}; // the opening's DiscLanguage while it plays

DiscLanguage own_voice() {
    return opening_voice_of(DiscLanguage(port_disc_info()->language));
}

// the player's choice, else the disc's own
DiscLanguage wanted_voice() {
    DiscLanguage voice;
    return disc_language_from_code(port_settings.opening_voice, &voice) ? voice : own_voice();
}

int read_sectors(void *context, uint32_t sector, uint32_t sectors, void *buffer) {
    return static_cast<port::DiscFile *>(context)->read(sector, sectors, buffer);
}

fs::path utf8_path(const std::string &text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

// the opening's sound from the first added disc that has it with this voice; nullptr when none gives it
uint8_t *load_from_added_disc(DiscLanguage voice, uint32_t *pcm_size) {
    const char *data = port_data_dir();
    if (data == nullptr)
        return nullptr;
    for (const port::KnownDisc &disc : port::disc_list_load(utf8_path(data)).discs) {
        if ((disc.languages >> voice & 1u) == 0)
            continue;
        std::optional<port::DiscFile> movie = port::DiscFile::open(utf8_path(disc.path), voice, OPENING);
        uint8_t *pcm = movie ? port_mpeg_load_pcm(read_sectors, &*movie, 0, movie->size(), pcm_size) : nullptr;
        std::fprintf(stderr, "[opening] the %s voice from %s%s\n", disc_language_code(voice), disc.path.c_str(),
                     pcm != nullptr ? "" : ": cannot be read");
        if (pcm != nullptr)
            return pcm;
    }
    return nullptr;
}

} // namespace

extern "C" uint8_t *port_opening_voice_load(uint32_t movie_lsn, uint32_t *pcm_size) {
    uint32_t opening_lsn = 0;
    if (!port_disc_find(OPENING, &opening_lsn, nullptr) || movie_lsn != opening_lsn)
        return nullptr;
    DiscLanguage voice = wanted_voice();
    uint8_t *pcm = voice != own_voice() ? load_from_added_disc(voice, pcm_size) : nullptr;
    voice_playing = pcm != nullptr ? voice : own_voice();
    return pcm;
}

extern "C" void port_opening_voice_end(void) {
    voice_playing = NOT_PLAYING;
}

extern "C" OpeningSubtitle port_opening_subtitle(void) {
    int voice = voice_playing;
    if (voice == NOT_PLAYING || voice == port_own_language())
        return {};
    OpeningSubtitle now = opening_subtitle_at(DiscLanguage(voice), port_movie_audio_seconds());
    if (now.text != nullptr)
        now.text = port_own_text(now.text);
    return now;
}
