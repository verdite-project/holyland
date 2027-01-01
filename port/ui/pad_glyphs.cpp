// A controller's buttons as pictures for the player menu: pad_glyphs.hpp
#include "pad_glyphs.hpp"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_version.h>

#include <cstdio>

extern "C" {
#include "port/controls.h"
}

namespace ui {

namespace {

constexpr int BUTTON_COUNT = int(PadButton::nunchuk_swing) + 1;

// Each family's font and its pictures, by PadButton, as Kenney's maps name them (fonts/kenney_input_*_map.txt): the
// outlined ones, which sit better with the menu's thin lines than the filled
struct FamilyGlyphs {
    const char *css_class;
    char32_t glyph[BUTTON_COUNT];
};

constexpr FamilyGlyphs families[] = {
    // PadFamily::xbox
    {"xbox",
     {
         0xE005, // south: xbox_button_a_outline
         0xE007, // east: xbox_button_b_outline
         0xE01F, // west: xbox_button_x_outline
         0xE021, // north: xbox_button_y_outline
         0xE01D, // back: xbox_button_view_outline
         0xE015, // start: xbox_button_menu_outline
         0xE046, // left_stick: xbox_ls_outline
         0xE04C, // right_stick: xbox_rs_outline
         0xE044, // left_shoulder: xbox_lb_outline
         0xE04A, // right_shoulder: xbox_rb_outline
         0xE048, // left_trigger: xbox_lt_outline
         0xE04E, // right_trigger: xbox_rt_outline
         0xE036, // dpad_up: xbox_dpad_up_outline
         0xE025, // dpad_down: xbox_dpad_down_outline
         0xE029, // dpad_left: xbox_dpad_left_outline
         0xE02C, // dpad_right: xbox_dpad_right_outline
         0xE038, // dpad_vertical: xbox_dpad_vertical_outline
         0xE027, // dpad_horizontal: xbox_dpad_horizontal_outline
     }},
    // PadFamily::playstation
    {"playstation",
     {
         0xE04C, // south: playstation_button_cross_outline
         0xE042, // east: playstation_button_circle_outline
         0xE052, // west: playstation_button_square_outline
         0xE054, // north: playstation_button_triangle_outline
         0xE021, // back: playstation5_button_create_outline
         0xE027, // start: playstation5_button_options_outline
         0xE04E, // left_stick: playstation_button_l3_outline
         0xE050, // right_stick: playstation_button_r3_outline
         0xE07B, // left_shoulder: playstation_trigger_l1_outline
         0xE083, // right_shoulder: playstation_trigger_r1_outline
         0xE07F, // left_trigger: playstation_trigger_l2_outline
         0xE087, // right_trigger: playstation_trigger_r2_outline
         0xE061, // dpad_up: playstation_dpad_up_outline
         0xE058, // dpad_down: playstation_dpad_down_outline
         0xE05C, // dpad_left: playstation_dpad_left_outline
         0xE05F, // dpad_right: playstation_dpad_right_outline
         0xE063, // dpad_vertical: playstation_dpad_vertical_outline
         0xE05A, // dpad_horizontal: playstation_dpad_horizontal_outline
     }},
    // PadFamily::nintendo: B where Xbox's A sits, A where its B, Y where its X, X where its Y
    {"nintendo",
     {
         0xE007, // south: switch_button_b_outline
         0xE005, // east: switch_button_a_outline
         0xE01B, // west: switch_button_y_outline
         0xE019, // north: switch_button_x_outline
         0xE00D, // back: switch_button_minus_outline
         0xE00F, // start: switch_button_plus_outline
         0xE05E, // left_stick: switch_stick_l_press
         0xE066, // right_stick: switch_stick_r_press
         0xE00B, // left_shoulder: switch_button_l_outline
         0xE011, // right_shoulder: switch_button_r_outline
         0xE01D, // left_trigger: switch_button_zl_outline
         0xE01F, // right_trigger: switch_button_zr_outline
         0xE03D, // dpad_up: switch_dpad_up_outline
         0xE034, // dpad_down: switch_dpad_down_outline
         0xE038, // dpad_left: switch_dpad_left_outline
         0xE03B, // dpad_right: switch_dpad_right_outline
         0xE03F, // dpad_vertical: switch_dpad_vertical_outline
         0xE036, // dpad_horizontal: switch_dpad_horizontal_outline
         0xE01C, // left_click: switch_button_zl
         0xE01E, // right_click: switch_button_zr
         0xE009, // home: switch_button_home_outline
     }},
    // PadFamily::gamecube (0: its font has no picture, the Switch's is shown)
    {"gamecube",
     {
         0xE001, // south: gamecube_button_a_outline
         0xE00D, // east: gamecube_button_x_tilted_outline (as the button sits)
         0xE003, // west: gamecube_button_b_outline
         0xE011, // north: gamecube_button_y_tilted_outline
         0,      // back
         0xE009, // start: gamecube_button_start_outline
         0xE025, // left_stick: gamecube_stick
         0xE026, // right_stick: gamecube_stick_c
         0,      // left_shoulder: ZL, which only Nintendo's Switch version of the controller has
         0xE013, // right_shoulder: gamecube_button_z_outline
         0xE046, // left_trigger: gamecube_trigger_l_outline
         0xE048, // right_trigger: gamecube_trigger_r_outline
         0xE022, // dpad_up: gamecube_dpad_up_outline
         0xE019, // dpad_down: gamecube_dpad_down_outline
         0xE01D, // dpad_left: gamecube_dpad_left_outline
         0xE020, // dpad_right: gamecube_dpad_right_outline
         0xE024, // dpad_vertical: gamecube_dpad_vertical_outline
         0xE01B, // dpad_horizontal: gamecube_dpad_horizontal_outline
         0xE045, // left_click: gamecube_trigger_l (filled: pressed all the way)
         0xE047, // right_click: gamecube_trigger_r
     }},
    // PadFamily::wii
    {"wii",
     {
         0xE007, // south: wii_button_a_outline
         0xE009, // east: wii_button_b_outline
         0xE003, // west: wii_button_1_outline
         0xE005, // north: wii_button_2_outline
         0xE011, // back: wii_button_minus_outline
         0xE013, // start: wii_button_plus_outline
         0xE03D, // left_stick: wii_stick
         0xE029, // right_stick: wii_controller_outline (its pointer)
         0xE00B, // left_shoulder: wii_button_c_outline
         0xE01D, // right_shoulder: wii_button_z_outline
         0,      // left_trigger
         0,      // right_trigger
         0xE03A, // dpad_up: wii_dpad_up_outline
         0xE031, // dpad_down: wii_dpad_down_outline
         0xE035, // dpad_left: wii_dpad_left_outline
         0xE038, // dpad_right: wii_dpad_right_outline
         0xE03C, // dpad_vertical: wii_dpad_vertical_outline
         0xE033, // dpad_horizontal: wii_dpad_horizontal_outline
         0,      // left_click
         0,      // right_click
         0xE00D, // home: wii_button_home_outline
         0xE02B, // swing: wii_controller_rotate_outline
         0xE027, // nunchuk_swing: wii_controller_nunchuk
     }},
};

} // namespace

const PadFont pad_fonts[5] = {
    {"fonts/kenney_input_xbox_series.ttf", "pad-xbox"},
    {"fonts/kenney_input_playstation_series.ttf", "pad-playstation"},
    {"fonts/kenney_input_nintendo_switch.ttf", "pad-nintendo"},
    {"fonts/kenney_input_nintendo_gamecube.ttf", "pad-gamecube"},
    {"fonts/kenney_input_nintendo_wii.ttf", "pad-wii"},
};

PadFamily pad_family(int sdl_gamepad_type) {
    switch (sdl_gamepad_type) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
        return PadFamily::playstation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
        return PadFamily::nintendo;
#if SDL_VERSION_ATLEAST(3, 4, 0) // (an older SDL has no name for it)
    case SDL_GAMEPAD_TYPE_GAMECUBE:
        return PadFamily::gamecube;
#endif
    default:
        return PadFamily::xbox;
    }
}

namespace {

std::optional<PadButton> button_of_binding(int binding) {
    int code = BINDING_CODE(binding);
    if (BINDING_KIND(binding) == BINDING_TRIGGER) {
        if (code == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
            return PadButton::left_trigger;
        }
        if (code == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
            return PadButton::right_trigger;
        }
        return std::nullopt;
    }
    if (BINDING_KIND(binding) != BINDING_PAD) {
        return std::nullopt;
    }
    switch (code) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return PadButton::south;
    case SDL_GAMEPAD_BUTTON_EAST: return PadButton::east;
    case SDL_GAMEPAD_BUTTON_WEST: return PadButton::west;
    case SDL_GAMEPAD_BUTTON_NORTH: return PadButton::north;
    case SDL_GAMEPAD_BUTTON_BACK: return PadButton::back;
    case SDL_GAMEPAD_BUTTON_START: return PadButton::start;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return PadButton::left_stick;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return PadButton::right_stick;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return PadButton::left_shoulder;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return PadButton::right_shoulder;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return PadButton::dpad_up;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return PadButton::dpad_down;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return PadButton::dpad_left;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return PadButton::dpad_right;
    case SDL_GAMEPAD_BUTTON_MISC3: return PadButton::left_click;
    case SDL_GAMEPAD_BUTTON_MISC4: return PadButton::right_click;
    case SDL_GAMEPAD_BUTTON_GUIDE: return PadButton::home;
    case SDL_GAMEPAD_BUTTON_MISC2: return PadButton::swing;
    case SDL_GAMEPAD_BUTTON_MISC5: return PadButton::nunchuk_swing;
    default: return std::nullopt; // the extra ones: no picture
    }
}

} // namespace

std::optional<PadButton> pad_button_of_binding(int binding, PadFamily family) {
    const std::optional<PadButton> button = button_of_binding(binding);
    // (one family's own: a Switch's picture would not do for it, as it does for the rest)
    const bool own = button == PadButton::home || button == PadButton::swing ||
                     button == PadButton::nunchuk_swing;
    return own && families[int(family)].glyph[int(*button)] == 0 ? std::nullopt : button;
}

std::string pad_glyph_rml(PadFamily family, PadButton button) {
    const FamilyGlyphs &own = families[int(family)];
    // (the Switch's font has every button; its shoulder pair ZL and L sits as the GameCube's ZL and Z do)
    const bool gamecube_zl = family == PadFamily::gamecube && button == PadButton::left_shoulder;
    const PadButton shown = gamecube_zl ? PadButton::left_trigger : button;
    const FamilyGlyphs &glyphs = own.glyph[int(button)] != 0 ? own : families[int(PadFamily::nintendo)];
    char text[64];
    std::snprintf(text, sizeof(text), "<pad class=\"%s\">&#x%X;</pad>", glyphs.css_class,
                  unsigned(glyphs.glyph[int(shown)]));
    return text;
}

} // namespace ui
