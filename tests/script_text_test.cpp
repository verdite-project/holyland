// Map scripts as text (port/map_file/script_text.hpp).
//
//   script_text_test                  the tests
//   script_text_test --maps FILE...   the game's own maps: every script made text and back, the same byte for byte
#include "script_text.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include "little_endian.hpp"
#include "map_contents.hpp"

namespace {

using namespace port::map;

int failed, checked;

void check(const std::string &what, bool ok) {
    checked++;
    failed += ok ? 0 : 1;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
}

std::vector<std::uint32_t> words(const std::string &text) {
    std::string error;
    const auto script = script_from_text(text, &error);
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; script && i < script->size(); i += 4) {
        out.push_back(get32(*script, i));
    }
    return out;
}

// Whether it is refused, with a message that has `about` in it
bool refused(const std::string &text, const std::string &about) {
    std::string error;
    const bool made = script_from_text(text, &error).has_value();
    if (made || error.find(about) == std::string::npos) {
        std::printf("     said: %s\n", error.c_str());
        return false;
    }
    return true;
}

void from_text() {
    check("a command", words("script 1\nwait 30\nend\n") ==
                           std::vector<std::uint32_t>{0x01900001, 0x00010001, 0x00040000, 30, 0x01910000, 0x01907FFE, 0x01910000, 0});
    check("a float, a variable, an answer", words("script 2\nsin 0.5 >local.f32[4]\nend") ==
                           std::vector<std::uint32_t>{0x01900002, 0x00DA0002, 0x00060000, 0x3F000000, 0x00060012, 4, 0x01910000, 0x01907FFE,
                                                      0x01910000, 0, 0, 0});
    check("jumps back and on", words("script 3\nagain:\nif items.u8[6] == 0 else on\njump again\non:\nend") ==
                           std::vector<std::uint32_t>{0x01900003, 0x01920100, 1, 0x00010401, 6, 0, 0x00040000, 0, 0x0197FFF8, 0x01910000,
                                                      0x01907FFE, 0x01910000});
    check("a sum", words("script 4\nlocal.s32[0] = local.s32[0] + 1\nend").size() == 16);
    const std::string text = "script 9\n together\n wait 1\n shake_camera 1.5 20\n start\n if 1 == 1 and 2 != -3 else out\n"
                             " shared.f32[0x10] = game2.f32[0] * 2.0 - 1e-05\nout:\n jump out\nscript 32767\nend\n";
    const auto script = script_from_text(text, nullptr);
    const auto told = script ? script_to_text(*script, nullptr) : std::nullopt;
    check("text of a script makes it again", told && script_from_text(*told, nullptr) == script);
}

void own_map_words() {
    std::string heard;
    const OwnMapWords own = {50, [&](const std::string &text) { heard = text; return 8000; }};
    const auto script = script_from_text("script 1\nhere.u8[3] = 1 # once\nshow_notice \"A \\\"b\\\" # c\\nd\" 1\nend", nullptr, &own);
    check("the map's own flags", script && get32(*script, 4) == 0x01960005 && get32(*script, 8) == 0x00010A01 && get32(*script, 12) == 50 * 64 + 3);
    check("text in quotes", script && heard == "A \"b\" # c\nd" && get32(*script, 0x24) == 8000);
    const auto wrong = [&](const char *text, const OwnMapWords *words) { return !script_from_text(text, nullptr, words); };
    check("only in such a map", wrong("script 1\nhere.u8[3] = 1\nend", nullptr) && wrong("script 1\nshow_notice \"a\"\nend", nullptr));
    check("no more than 64 flags, text that ends", wrong("script 1\nhere.u8[64] = 1\nend", &own) && wrong("script 1\nshow_notice \"a\nend", &own));
    const OwnMapWords full = {50, [](const std::string &) { return 0; }};
    check("no room for a message", wrong("script 1\nshow_notice \"a\"\nend", &full));
}

void refusals() {
    check("an unknown command, with its line", refused("script 1\n\n  fly 3\nend", "line 3: there is no command \"fly\""));
    check("a label that is not there", refused("script 1\njump there\nend", "there is no label \"there\""));
    check("no end", refused("script 1\nwait 1\n", "no \"end\"") && refused("script 1\nwait 1\nscript 2\nend", "line 3"));
    check("nothing before a script", refused("wait 1", "before the first"));
    check("an if that goes back", refused("script 1\nup:\nif 1 == 1 else up\nend", "below it"));
    check("bad values", refused("script 1\nwait x\nend", "not a variable") &&
                            refused("script 1\nwait local.s32[0x1FD]\nend", "a place") &&
                            refused("script 1\nwait local.s99[0]\nend", "type") &&
                            refused("script 1\nwait 1.5.2\nend", "not a value"));
    check("a constant cannot be set", refused("script 1\n3 = 4\nend", "only a variable"));
    check("and with or", refused("script 1\nif 1 == 1 and 2 == 2 or 3 == 3 else x\nx:\nend", "in one \"if\""));
    check("a script that is cut short", !script_to_text(Blob{1, 0, 0x90, 1}, nullptr) && !script_to_text({}, nullptr));
}

int game_maps(int count, char **names) {
    for (int i = 0; i < count; i++) {
        std::ifstream in(names[i], std::ios::binary);
        const Blob file{std::istreambuf_iterator<char>(in), {}};
        std::string error;
        const auto map = MapContents::read(file, &error);
        const auto text = map ? script_to_text(map->script, &error) : std::nullopt;
        const auto script = text ? script_from_text(*text, &error) : std::nullopt;
        check(std::string(names[i]) + " " + error, script && *script == map->script);
    }
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}

} // namespace

int main(int argc, char **argv) {
    if (argc > 2 && std::string_view(argv[1]) == "--maps") {
        return game_maps(argc - 2, argv + 2);
    }
    from_text();
    own_map_words();
    refusals();
    std::printf("%d of %d failed\n", failed, checked);
    return failed != 0;
}
