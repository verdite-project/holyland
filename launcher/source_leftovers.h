// The files an older release left in content/src. The launcher's own updates replace content/ whole, but another program's
// (or a player's own unzipping) can put a new release over the old one, and a file the new release no longer has stays: a
// 0.4.0's port/gs/scene/scn_shaders.h was found before shaders_made/'s and stopped a 0.4.7's build.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace launcher {

namespace fs = std::filesystem;

struct Leftovers {
    std::vector<std::string> removed; // paths in content/, as the manifest writes them
    std::vector<std::string> kept;    // those that could not be removed, each with why
};

// Removes every file of content/src that content/manifest.txt (packaging/manifest.sh) does not list. Nothing is touched
// without a manifest that reads whole and lists the source: a developer's content/ has none. Names differing only in
// case are the same file: a file written over on Windows keeps its old name's case.
Leftovers remove_source_leftovers(const fs::path &content);

} // namespace launcher
