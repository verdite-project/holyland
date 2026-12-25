#include "mod_files.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

extern "C" {
#include "port/mods.h"
}
#include "scripts_project.hpp"

namespace port::verdot {
namespace {

namespace fs = std::filesystem;

// Nothing outside the mod's folder, whatever the path says
bool is_path_within(std::string_view path) {
    return !path.empty() && path.front() != '/' && path.find_first_of("\\:") == path.npos && path.find("..") == path.npos;
}

} // namespace

std::optional<std::vector<std::byte>> bytes_of_mod_file(std::string_view file, std::size_t most_bytes) {
    const std::size_t cut = file.find('/');
    const std::string path(cut == std::string_view::npos ? "" : file.substr(cut + 1));
    const PortMod *mod = port_mods_by_id(std::string(file.substr(0, cut)).c_str());
    if (mod == nullptr || !mod->on || !is_path_within(path)) {
        return std::nullopt;
    }
    const fs::path at = utf8_path(mod->folder) / utf8_path(path.c_str());
    std::error_code error;
    const std::uintmax_t size = fs::file_size(at, error);
    if (error || size > most_bytes) {
        return std::nullopt;
    }
    std::vector<std::byte> out(static_cast<std::size_t>(size));
    std::ifstream in(at, std::ios::binary);
    if (!in.read(reinterpret_cast<char *>(out.data()), static_cast<std::streamsize>(out.size()))) {
        return std::nullopt;
    }
    return out;
}

} // namespace port::verdot
