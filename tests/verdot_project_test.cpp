// The scripts' project (port/verdot/scripts_project.hpp): what is copied, what is listed for Godot, and a mod that
// names a class left out whole.
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "scripts_project.hpp"

namespace fs = std::filesystem;
using port::verdot::class_name_line;
using port::verdot::has_scripts;
using port::verdot::has_story;
using port::verdot::make_scripts_project;
using port::verdot::ModFolder;

static int failures;

#define CHECK(x)                                                                    \
    do {                                                                            \
        if (!(x)) {                                                                 \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #x); \
            failures++;                                                             \
        }                                                                           \
    } while (0)

static void write(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

static std::string read(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

int main(int argc, char **argv) {
    const fs::path root = argc > 1 ? fs::path(argv[1]) : fs::temp_directory_path() / "verdot_project_test";
    fs::remove_all(root);
    const fs::path api = root / "program/verdot", mods = root / "mods", run = root / "run";
    write(api / "addons/verdot/holyland/api/holyland_game.gd", "## The game\nclass_name HolylandGame\nextends RefCounted\n");
    write(api / "addons/verdot/holyland/api/holyland_behavior.gd", "@abstract\nclass_name HolylandBehavior extends RefCounted\n");
    write(api / "addons/verdot/holyland/api/game_link.gd", "extends RefCounted\n");
    write(api / "addons/verdot/holyland/content/holyland_item.gd", "@tool\nclass_name HolylandItem\nextends Resource\n");
    write(mods / "good/scripts/drain.gd", "extends HolylandWeaponBehavior\n# class_name in a comment is fine\n");
    write(mods / "good/items/gem.tres", "[gd_resource type=\"Resource\" uid=\"uid://own\" format=3]\n\n"
                                        "[ext_resource type=\"Script\" uid=\"uid://v210wyavs8uo\" path=\"res://a.gd\" id=\"1\"]\n");
    write(mods / "good/maps/060/map.glb", "glTF");
    write(mods / "named/main.gd", "extends HolylandModBehavior\nclass_name Sword # two mods could both say it\n");
    write(mods / "data/content.json", "{}");
    write(mods / "data/story.json", "{\"format\": 1}");
    write(run / "stale.txt", "from the last start");

    CHECK(has_scripts(mods / "good") && has_scripts(mods / "named") && !has_scripts(mods / "data"));
    CHECK(has_story(mods / "data") && !has_story(mods / "good") && !has_story(mods / "nowhere"));
    CHECK(class_name_line("extends Node\nclass_name  Foo\n") == "class_name Foo");
    CHECK(class_name_line("extends Node\n  # class_name Foo\n").empty());
    CHECK(class_name_line("class_name Bar extends Node\n") == "class_name Bar");

    const ModFolder list[] = {{"good", mods / "good"}, {"named", mods / "named"}, {"data", mods / "data"}};
    const auto project = make_scripts_project(run, api, list);
    CHECK((project.mods == std::vector<std::string>{"good", "data"}));
    CHECK(project.problems.size() == 1 && project.problems[0].find("named") == 0 &&
          project.problems[0].find("class_name Sword") != std::string::npos);
    CHECK(!fs::exists(run / "stale.txt"));
    CHECK(read(run / "mods/good/scripts/drain.gd").find("HolylandWeaponBehavior") != std::string::npos);
    CHECK(fs::exists(run / "mods/good/items/gem.tres") && !fs::exists(run / "mods/good/maps/060/map.glb"));
    CHECK(read(run / "mods/good/items/gem.tres") == "[gd_resource type=\"Resource\" uid=\"uid://own\" format=3]\n\n"
                                                    "[ext_resource type=\"Script\" path=\"res://a.gd\" id=\"1\"]\n");
    CHECK(!fs::exists(run / "mods/named"));
    CHECK(read(run / "mods/data/story.json") == "{\"format\": 1}" && !fs::exists(run / "mods/data/content.json"));
    CHECK(fs::exists(run / "addons/verdot/holyland/api/game_link.gd") && fs::exists(run / "project.godot"));

    const std::string classes = read(run / ".godot/global_script_class_cache.cfg");
    CHECK(classes.find("\"class\": &\"HolylandGame\",") != std::string::npos);
    CHECK(classes.find("\"base\": &\"RefCounted\",\n\"class\": &\"HolylandBehavior\",") != std::string::npos);
    CHECK(classes.find("\"is_abstract\": true") != std::string::npos);
    CHECK(classes.find("\"path\": \"res://addons/verdot/holyland/content/holyland_item.gd\"") != std::string::npos);
    CHECK(classes.find("\"is_tool\": true") != std::string::npos);
    CHECK(classes.find("game_link") == std::string::npos);

    // no API: nothing runs
    const auto none = make_scripts_project(root / "run2", root / "nowhere", list);
    CHECK(none.mods.empty() && !none.problems.empty());

    fs::remove_all(root);
    std::printf("%s\n", failures == 0 ? "verdot_project: ok" : "verdot_project: FAILED");
    return failures == 0 ? 0 : 1;
}
