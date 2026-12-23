// The Godot project mods' scripts run in (scripts_project.hpp)
#include "scripts_project.hpp"

#include "port/verdot.h"

#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <system_error>

namespace port::verdot {
namespace fs = std::filesystem;
namespace {

constexpr std::uintmax_t kMostFileBytes = 4u << 20;  // a script or resource larger is not a mod's own writing
constexpr std::uintmax_t kMostModBytes = 64u << 20;

bool is_script(const fs::path &path) { return path.extension() == ".gd"; }
bool is_story(const fs::path &path) { return path.filename() == "story.json"; }

std::optional<std::string> read_file(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream text;
    text << in.rdbuf();
    if (in.bad()) {
        return std::nullopt;
    }
    return text.str();
}

bool write_file(const fs::path &path, std::string_view text) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(out.flush());
}

// The first word after `word` at the start of a line, "" when no line starts with it
std::string word_after(std::string_view text, std::string_view word) {
    std::size_t at = 0;
    while (at < text.size()) {
        std::size_t end = text.find('\n', at);
        std::string_view line = text.substr(at, end == std::string_view::npos ? text.npos : end - at);
        if (line.starts_with(word) && line.size() > word.size() && (line[word.size()] == ' ' || line[word.size()] == '\t')) {
            line.remove_prefix(word.size());
            std::size_t first = line.find_first_not_of(" \t");
            std::size_t last = line.find_first_of(" \t\r#:", first);
            return first == line.npos ? std::string() : std::string(line.substr(first, last == line.npos ? line.npos : last - first));
        }
        if (end == std::string_view::npos) {
            break;
        }
        at = end + 1;
    }
    return {};
}

// The class a script extends: "extends X" on a line of its own or after its class_name
std::string base_of(std::string_view text) {
    std::string base = word_after(text, "extends");
    if (!base.empty()) {
        return base;
    }
    const std::size_t at = text.find("class_name ");
    const std::size_t end = text.find('\n', at);
    const std::string_view line = at == text.npos ? std::string_view() : text.substr(at, end == text.npos ? text.npos : end - at);
    const std::size_t extends = line.find(" extends ");
    return extends == line.npos ? std::string() : word_after(line.substr(extends + 1), "extends");
}

bool has_line_starting(std::string_view text, std::string_view start) {
    return text.starts_with(start) || text.find("\n" + std::string(start)) != text.npos;
}

// The files under `folder` a project copies, by their path from it; none through a link
std::vector<fs::path> copied_files(const fs::path &folder, std::string &problem) {
    std::vector<fs::path> files;
    std::error_code error;
    std::uintmax_t total = 0;
    for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const fs::directory_entry &entry = *it;
        if (entry.is_symlink(error) || !entry.is_regular_file(error) || !is_copied(entry.path())) {
            continue;
        }
        std::uintmax_t size = entry.file_size(error);
        total += size;
        if (error || size > kMostFileBytes || total > kMostModBytes) {
            problem = "its files are too large: " + fs::relative(entry.path(), folder).generic_string();
            return {};
        }
        files.push_back(fs::relative(entry.path(), folder));
    }
    if (error) {
        problem = "its folder could not be read: " + error.message();
        return {};
    }
    return files;
}

struct ApiClass {
    std::string name, base, path;
    bool is_tool, is_abstract;
};

// Godot's list of the classes scripts may name (ScriptServer::save_global_classes' form)
std::string class_list(const std::vector<ApiClass> &classes) {
    std::string text = "list=[";
    for (std::size_t i = 0; i < classes.size(); i++) {
        const ApiClass &c = classes[i];
        text += i == 0 ? "{\n" : ", {\n";
        text += "\"base\": &\"" + c.base + "\",\n\"class\": &\"" + c.name + "\",\n\"icon\": \"\",\n";
        text += std::string("\"is_abstract\": ") + (c.is_abstract ? "true" : "false") + ",\n";
        text += std::string("\"is_tool\": ") + (c.is_tool ? "true" : "false") + ",\n";
        text += "\"language\": &\"GDScript\",\n\"path\": \"" + c.path + "\"\n}";
    }
    return text + "]\n";
}

constexpr std::string_view kProjectFile =
    "; Holyland's project for mods' scripts, made at each start (port/include/port/verdot.h)\n"
    "config_version=5\n\n"
    "[application]\n\n"
    "config/name=\"Holyland Mods' Scripts\"\n"
    "config/use_custom_user_dir=true\n"
    "config/custom_user_dir_name=\"holyland/verdot\"\n"
    "run/low_processor_mode_sleep_usec=0\n\n"
    "[debug]\n\n"
    "file_logging/enable_file_logging=false\n";

bool copy_api(const fs::path &api, const fs::path &run, std::vector<std::string> &problems) {
    std::vector<ApiClass> classes;
    std::string problem;
    for (const fs::path &file : copied_files(api / "addons", problem)) {
        std::optional<std::string> text = read_file(api / "addons" / file);
        if (!text || !write_file(run / "addons" / file, *text)) {
            problems.push_back("the scripts' API file " + file.generic_string() + " could not be copied");
            return false;
        }
        std::string name = word_after(*text, "class_name");
        if (is_script(file) && !name.empty()) {
            classes.push_back({name, base_of(*text), "res://addons/" + file.generic_string(),
                               has_line_starting(*text, "@tool"), has_line_starting(*text, "@abstract")});
        }
    }
    if (!problem.empty() || classes.empty()) {
        problems.push_back("the scripts' API is not in " + api.string() + (problem.empty() ? "" : ": " + problem));
        return false;
    }
    return write_file(run / ".godot/global_script_class_cache.cfg", class_list(classes)) &&
           write_file(run / "project.godot", kProjectFile);
}

// A resource's links to other files by path alone: the IDs the editor gave them (uid="uid://...") mean nothing in this
// project, and Godot says so for each
std::string without_uids(std::string text) {
    std::size_t at = 0;
    while ((at = text.find("[ext_resource", at)) != std::string::npos) {
        const std::size_t end = text.find(']', at);
        const std::size_t uid = text.find(" uid=\"", at);
        if (end == std::string::npos) {
            break;
        }
        if (uid != std::string::npos && uid < end) {
            const std::size_t close = text.find('"', uid + 6);
            if (close != std::string::npos && close < end) {
                text.erase(uid, close + 1 - uid);
                continue;
            }
        }
        at = end;
    }
    return text;
}

// One mod's scripts and resources into the project; false (and why) when it is left out
bool copy_mod(const ModFolder &mod, const fs::path &run, std::string &problem) {
    std::vector<fs::path> files = copied_files(mod.folder, problem);
    std::map<fs::path, std::string> texts;
    for (const fs::path &file : files) {
        std::optional<std::string> text = read_file(mod.folder / file);
        if (!text) {
            problem = "it cannot be read: " + file.generic_string();
            return false;
        }
        if (is_script(file) && !class_name_line(*text).empty()) {
            problem = file.generic_string() + " says \"" + class_name_line(*text) +
                      "\": class names are one list for every mod, so a mod's scripts preload each other instead";
            return false;
        }
        texts.emplace(file, file.extension() == ".tres" ? without_uids(std::move(*text)) : std::move(*text));
    }
    if (!problem.empty()) {
        return false;
    }
    for (const auto &[file, text] : texts) {
        if (!write_file(run / "mods" / mod.id / file, text)) {
            problem = "it could not be copied: " + file.generic_string();
            return false;
        }
    }
    return true;
}

} // namespace

bool is_copied(const fs::path &file) { return is_script(file) || is_story(file) || file.extension() == ".tres"; }

bool has_story(const fs::path &mod_folder) {
    std::error_code error;
    return fs::is_regular_file(mod_folder / "story.json", error);
}

bool has_scripts(const fs::path &mod_folder) {
    std::error_code error;
    for (fs::recursive_directory_iterator it(mod_folder, error), end; !error && it != end; it.increment(error)) {
        if (!it->is_symlink(error) && it->is_regular_file(error) && is_script(it->path())) {
            return true;
        }
    }
    return false;
}

std::string class_name_line(std::string_view script) {
    std::string name = word_after(script, "class_name");
    return name.empty() ? std::string() : "class_name " + name;
}

ScriptsProject make_scripts_project(const fs::path &run, const fs::path &api, std::span<const ModFolder> mods) {
    ScriptsProject project;
    std::error_code error;
    fs::remove_all(run, error);
    if (error || !copy_api(api, run, project.problems)) {
        if (error) {
            project.problems.push_back("the old " + run.string() + " could not be removed: " + error.message());
        }
        return project;
    }
    for (const ModFolder &mod : mods) {
        std::string problem;
        if (copy_mod(mod, run, problem)) {
            project.mods.push_back(mod.id);
        } else {
            project.problems.push_back(mod.id + "'s scripts are left out: " + problem);
        }
    }
    return project;
}

} // namespace port::verdot

extern "C" int port_verdot_folder_has_scripts(const char *mod_folder) {
    return mod_folder != nullptr && port::verdot::has_scripts(port::verdot::utf8_path(mod_folder)) ? 1 : 0;
}

extern "C" int port_verdot_folder_has_story(const char *mod_folder) {
    return mod_folder != nullptr && port::verdot::has_story(port::verdot::utf8_path(mod_folder)) ? 1 : 0;
}
