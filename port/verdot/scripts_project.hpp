// The Godot project mods' scripts run in (port/include/port/verdot.h has its layout): made afresh at each start from
// the program's API files and the scripts of the mods on. Plain files only: no Godot here. Any thread.
#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace port::verdot {

struct ModFolder {
    std::string id;               // "my-mod"
    std::filesystem::path folder; // <mods>/my-mod
};

struct ScriptsProject {
    std::vector<std::string> mods; // those whose scripts are in it, in the order given
    std::vector<std::string> problems; // a mod or file left out, and why: for the log
};

// A path from UTF-8 text (as the program keeps its paths)
inline std::filesystem::path utf8_path(const char *text) {
    return std::filesystem::path(reinterpret_cast<const char8_t *>(text));
}

// Whether a mod's folder has scripts (a .gd file anywhere in it)
bool has_scripts(const std::filesystem::path &mod_folder);
// Whether it has a story.json, which the scripts' engine tells: no code of the mod's
bool has_story(const std::filesystem::path &mod_folder);
// Whether a mod's file goes to the project: a script, a resource or its story
bool is_copied(const std::filesystem::path &file);

// The line of a script that names a class for every mod ("class_name Sword"), "" when it has none
std::string class_name_line(std::string_view script);

// Makes the project at `run` (its old files gone first): `api` is the program's verdot folder, whose addons/ is
// copied as it is and whose classes are listed for Godot (.godot/global_script_class_cache.cfg); then each mod's .gd
// and .tres files and its story.json to mods/<id>/. A mod with a script that says class_name is left out whole.
ScriptsProject make_scripts_project(const std::filesystem::path &run, const std::filesystem::path &api,
                                    std::span<const ModFolder> mods);

} // namespace port::verdot
