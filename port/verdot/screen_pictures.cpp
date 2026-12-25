// The mods' pictures on the screen (port/include/port/screen_pictures.h): Verdot's ScreenPictures, with the files of this game's mods.
#include <string>

#include <screen_pictures.hpp>

extern "C" {
#include "port/screen_pictures.h"
}
#include "mod_files.hpp"

static_assert(PORT_SCREEN_PICTURE_WHOLE == verdot::kWholeScreen);

namespace {

struct Screen {
    verdot::ScreenPictures pictures{[](std::string_view file) { return port::verdot::bytes_of_mod_file(file, verdot::kMostPictureBytes); }};
    bool hud_hidden = false;
    std::string problem; // what a function says stays good until the next call
};

Screen &screen() {
    static Screen kept;
    return kept;
}

} // namespace

extern "C" const char *port_screen_picture_set(const char *mod, const char *name, const char *file, const PortPicturePlace *place) {
    screen().problem = screen().pictures.show(mod, name, file, {place->across, place->down, place->height, place->part});
    return screen().problem.empty() ? nullptr : screen().problem.c_str();
}

extern "C" void port_screen_picture_remove(const char *mod, const char *name) {
    screen().pictures.hide(mod, name);
}

extern "C" void port_screen_pictures_clear(void) {
    screen().pictures.clear();
    screen().hud_hidden = false;
}

extern "C" int port_screen_pictures_count(void) {
    return static_cast<int>(screen().pictures.size());
}

extern "C" int port_screen_picture_placed(int at, int width, int height, PortPlacedPicture *out) {
    const auto placed = at >= 0 ? screen().pictures.placed(static_cast<std::size_t>(at), width, height) : std::nullopt;
    if (!placed) {
        return 0;
    }
    *out = {placed->pixels->rgba.data(), placed->pixels->width, placed->pixels->height, placed->left, placed->top, placed->part};
    return 1;
}

extern "C" void port_hud_show(int shown) {
    screen().hud_hidden = shown == 0;
}

extern "C" int port_hud_is_shown(void) {
    return screen().hud_hidden ? 0 : 1;
}
