// One file of another disc (port/include/port/disc_file.hpp)
#include "port/disc_file.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

extern "C" {
#include "port/iso9660.h"
}

namespace port {

namespace fs = std::filesystem;

namespace {

constexpr std::uint32_t MAX_SYSTEM_CNF = 4096;

struct Extent {
    std::uint32_t lsn = 0;
    std::uint32_t size = 0;
};
using Listing = std::map<std::string, Extent>; // by the disc's path, upper case: "\DATA\KF4OP.PSS"

std::string upper(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    return out;
}

// fopen with a path in any script (Windows takes it as UTF-16)
std::FILE *open_file(const fs::path &file) {
#ifdef _WIN32
    return _wfopen(file.wstring().c_str(), L"rb");
#else
    return std::fopen(file.c_str(), "rb");
#endif
}

bool seek_to(std::FILE *file, std::uint64_t offset) {
#ifdef _WIN32
    return _fseeki64(file, (__int64)offset, SEEK_SET) == 0;
#else
    return fseeko(file, (off_t)offset, SEEK_SET) == 0;
#endif
}

void list_file(void *context, const char *path, std::uint32_t lsn, std::uint32_t size) {
    (*static_cast<Listing *>(context))[upper(path)] = {lsn, size};
}

std::uint32_t sectors_of(std::uint32_t size) {
    return size / DISC_IMAGE_SECTOR_SIZE + (size % DISC_IMAGE_SECTOR_SIZE != 0 ? 1 : 0);
}

// The disc's path for the game's in `language`, from what its SYSTEM.CNF says; empty when it lacks the language
std::string path_on_disc(std::string_view system_cnf, DiscHasFile has_file, void *context, DiscLanguage language,
                         const char *game_path) {
    char boot[64];
    disc_boot_of(system_cnf.data(), system_cnf.size(), boot, sizeof(boot));
    DiscArchive archives[DISC_LANGUAGE_COUNT];
    int count = disc_archives_of(boot, has_file, context, archives);
    for (int i = 0; i < count; i++) {
        if (archives[i].language != language)
            continue;
        char path[256];
        disc_archive_path(disc_release_by_boot(boot), &archives[i], game_path, path, sizeof(path));
        return path;
    }
    return {};
}

int listed(const char *path, void *context) {
    return static_cast<const Listing *>(context)->count(upper(path)) != 0;
}

// The file at a disc's path ("\DATA\KF4OP.PSS") in an extracted disc's folder, its names in any case
std::optional<fs::path> find_in_folder(const fs::path &folder, std::string_view disc_path) {
    fs::path found = folder;
    while (!disc_path.empty()) {
        disc_path.remove_prefix(disc_path.front() == '\\' ? 1 : 0);
        std::string name = upper(disc_path.substr(0, disc_path.find('\\')));
        disc_path.remove_prefix(name.size());
        std::error_code error;
        fs::directory_iterator it(found, error), end;
        while (!error && it != end) {
            auto entry = it->path().filename().u8string();
            if (upper(std::string(entry.begin(), entry.end())) == name)
                break;
            it.increment(error);
        }
        if (error || it == end)
            return std::nullopt;
        found = it->path();
    }
    return found;
}

int in_folder(const char *path, void *context) {
    return find_in_folder(*static_cast<const fs::path *>(context), path).has_value();
}

} // namespace

std::optional<DiscFile> DiscFile::open_in_image(const fs::path &path, DiscLanguage language, const char *game_path) {
    std::FILE *file = open_file(path);
    if (file == nullptr)
        return std::nullopt;
    DiscImage *opened = nullptr;
    if (disc_image_open(file, &opened) != DISC_IMAGE_OK) // (owns the file from here)
        return std::nullopt;
    DiscFile disc;
    disc.image_.reset(opened);
    Listing files;
    if (iso9660_list(opened, nullptr, list_file, &files) != ISO9660_OK)
        return std::nullopt;

    auto cnf = files.find("\\SYSTEM.CNF");
    if (cnf == files.end() || cnf->second.size > MAX_SYSTEM_CNF)
        return std::nullopt;
    char text[MAX_SYSTEM_CNF];
    std::uint32_t cnf_sectors = sectors_of(cnf->second.size);
    if (disc_image_read(opened, cnf->second.lsn, cnf_sectors, text) != cnf_sectors)
        return std::nullopt;

    auto found = files.find(upper(path_on_disc({text, cnf->second.size}, listed, &files, language, game_path)));
    if (found == files.end())
        return std::nullopt;
    disc.lsn_ = found->second.lsn;
    disc.size_ = found->second.size;
    return disc;
}

std::optional<DiscFile> DiscFile::open_in_folder(const fs::path &folder, DiscLanguage language,
                                                 const char *game_path) {
    std::optional<fs::path> cnf = find_in_folder(folder, "\\SYSTEM.CNF");
    if (!cnf)
        return std::nullopt;
    std::unique_ptr<std::FILE, FileCloser> cnf_file(open_file(*cnf));
    if (!cnf_file)
        return std::nullopt;
    char text[MAX_SYSTEM_CNF];
    std::size_t length = std::fread(text, 1, sizeof(text), cnf_file.get());

    fs::path root = folder;
    std::string disc_path = path_on_disc({text, length}, in_folder, &root, language, game_path);
    std::optional<fs::path> path = disc_path.empty() ? std::nullopt : find_in_folder(folder, disc_path);
    if (!path)
        return std::nullopt;
    std::error_code error;
    std::uintmax_t size = fs::file_size(*path, error);
    if (error || size > UINT32_MAX)
        return std::nullopt;
    DiscFile disc;
    disc.file_.reset(open_file(*path));
    if (!disc.file_)
        return std::nullopt;
    disc.size_ = std::uint32_t(size);
    return disc;
}

std::optional<DiscFile> DiscFile::open(const fs::path &disc, DiscLanguage language, const char *game_path) {
    std::error_code error;
    return fs::is_directory(disc, error) ? open_in_folder(disc, language, game_path)
                                         : open_in_image(disc, language, game_path);
}

bool DiscFile::read(std::uint32_t sector, std::uint32_t sectors, void *buffer) {
    std::uint32_t count = sectors_of(size_);
    if (sector > count || sectors > count - sector)
        return false;
    if (image_)
        return disc_image_read(image_.get(), lsn_ + sector, sectors, buffer) == sectors;

    std::uint64_t from = std::uint64_t(sector) * DISC_IMAGE_SECTOR_SIZE;
    std::size_t wanted = std::size_t(sectors) * DISC_IMAGE_SECTOR_SIZE;
    std::size_t in_file = std::size_t(std::min<std::uint64_t>(wanted, size_ - std::min<std::uint64_t>(from, size_)));
    if (!seek_to(file_.get(), from) || std::fread(buffer, 1, in_file, file_.get()) != in_file)
        return false;
    std::memset(static_cast<char *>(buffer) + in_file, 0, wanted - in_file);
    return true;
}

} // namespace port
