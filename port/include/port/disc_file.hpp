// One file of a King's Field IV disc that is not the one played (that one is port/platform/disc.c's): the opening's
// sound from a disc the player added (port/opening_voice.h). An .iso, a .chd or an extracted disc's folder. One thread
// at a time; the disc is closed with the object.
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>

#include "port/disc_image.h"
#include "port/disc_release.h"

namespace port {

class DiscFile {
public:
    // The file the game names `game_path` ("\DATA\KF4OP.PSS") on the disc at `disc`, as that disc has it in `language`
    // ("\DATA\KF4OP_E.PSS"); nullopt when the disc cannot be read, or lacks the language or the file.
    static std::optional<DiscFile> open(const std::filesystem::path &disc, DiscLanguage language,
                                        const char *game_path);

    std::uint32_t size() const { return size_; }

    // Reads whole sectors (DISC_IMAGE_SECTOR_SIZE bytes) from the file's `sector`; the last one's rest is zeros. False
    // when they are not all the file's, or cannot be read.
    bool read(std::uint32_t sector, std::uint32_t sectors, void *buffer);

private:
    struct FileCloser {
        void operator()(std::FILE *file) const { std::fclose(file); }
    };
    struct ImageCloser {
        void operator()(DiscImage *image) const { disc_image_close(image); }
    };

    static std::optional<DiscFile> open_in_image(const std::filesystem::path &image, DiscLanguage language,
                                                 const char *game_path);
    static std::optional<DiscFile> open_in_folder(const std::filesystem::path &folder, DiscLanguage language,
                                                  const char *game_path);

    std::unique_ptr<DiscImage, ImageCloser> image_; // the disc's image, or
    std::unique_ptr<std::FILE, FileCloser> file_;   // the file itself, in a folder
    std::uint32_t lsn_ = 0;                         // in the image: its first sector
    std::uint32_t size_ = 0;
};

} // namespace port
