// The player menu's settings, as data (port/ui/settings_rows.hpp). Each row's get / set does what the settings
// overlay's control did (port/overlay/overlay.cpp), so settings.json and the command line work as they did.
#include "settings_rows.hpp"
#include "text_entry.hpp"

#include "disc_choice.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <iterator>
#include <string_view>

extern "C" {
#include "port/achievements.h"
#include "port/coop.h"
#include "port/antialias.h"
#include "port/fog.h"
#include "port/hdr.h"
#include "port/automap.h"
#include "port/cheats.h"
#include "port/cinematic.h"
#include "port/controller_layouts.h"
#include "port/controller_presets.h"
#include "port/controls.h"
#include "port/disc_release.h"
#include "port/game_restart.h"
#include "port/hands.h"
#include "port/discord_presence.h"
#include "port/hud_fade.h"
#include "port/host.h"
#include "port/live_settings.h"
#include "port/own_text.h"
#include "port/overlay.h"
#include "port/platform.h"
#include "port/present_vk.h"
#include "port/player_ui.h"
#include "port/problem_report.h"
#include "port/quick_history.h"
#include "port/quicksave.h"
#include "port/scene_depth.h"
#include "port/screen_shader.h"
#include "port/settings.h"
#include "port/stats.h"
#include "port/teleport.h"
#include "port/twin_stick.h"
#include "port/walk_keys.h"
#include "port/widescreen.h"
#include "port/wii_pointer.h"
#include "port/wii_remote.h"
#include "port/wii_swing.h"
}

#include "../overlay/update_badge.h"

namespace ui {

namespace {

void changed() {
    port_settings_changed();
}

const Choice on_off[] = {{"Off", 0}, {"On", 1}};

// ---- Display --------------------------------------------------------------------------------------------------------
int get_fullscreen() {
    return port_video_fullscreen();
}
void set_fullscreen(int on) {
    port_video_set_fullscreen(on);
    changed();
}

// The window's sizes (as the overlay's): the screen heights and the PS2's 448 lines once and twice, as wide as the
// picture's shape (width 0); then monitors' own sizes, which the picture is fitted into. A choice's value is its place.
struct WindowSize {
    int width, height;
};
const WindowSize window_sizes[] = {{0, 448},     {0, 720},     {0, 896},     {0, 900},     {0, 1080},    {0, 1440},
                                   {0, 2160},    {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 2160}, {3840, 2400}};
const Choice window_size_choices[] = {
    {"448p", 0},          {"720p", 1},          {"896p", 2},          {"900p", 3},
    {"1080p", 4},         {"1440p", 5},         {"2160p", 6},         {"2560 x 1440", 7},
    {"2560 x 1600", 8},   {"3440 x 1440", 9},   {"3840 x 2160", 10},  {"3840 x 2400", 11}};
static_assert(std::size(window_sizes) == std::size(window_size_choices));
int window_width(int width, int height) {
    if (width > 0) {
        return width;
    }
    PortShape shape = port_shape_of(port_options.widescreen, 0, 0); // (Fill's: 16:9)
    return (height * shape.across + shape.down / 2) / shape.down;
}
int get_window_size() {
    for (size_t i = 0; i < std::size(window_sizes); i++) {
        if (window_sizes[i].width == port_settings.window_width && window_sizes[i].height == port_settings.window_height) {
            return int(i);
        }
    }
    return -1;
}
void set_window_size(int index) {
    if (index < 0 || size_t(index) >= std::size(window_sizes)) {
        return;
    }
    port_settings.window_width = window_sizes[index].width;
    port_settings.window_height = window_sizes[index].height;
    port_video_apply_settings();
    changed();
}
void describe_window_size(int index, char *out, size_t size) {
    int width = port_settings.window_width, height = port_settings.window_height;
    if (index >= 0) {
        width = window_sizes[index].width;
        height = window_sizes[index].height;
    }
    std::snprintf(out, size, index >= 0 ? "%d x %d" : port_own_text("%d x %d (resized)"), window_width(width, height),
                  height);
}
bool windowed() {
    return !port_video_fullscreen();
}

// Stretch to Window: on_off's 0 and 1 are ASPECT_4_3 and ASPECT_STRETCH
static_assert(ASPECT_4_3 == 0 && ASPECT_STRETCH == 1);
int get_stretch() {
    return port_settings.aspect;
}
void set_stretch(int aspect) {
    port_settings.aspect = aspect;
    changed();
}

// (in port/widescreen.h's order: a shape is one entry there)
const std::array<Choice, PORT_SHAPE_COUNT> widescreen_shapes = [] {
    std::array<Choice, PORT_SHAPE_COUNT> choices{};
    for (int c = 0; c < PORT_SHAPE_COUNT; c++) {
        choices[size_t(c)] = {port_shape_choice(c)->label, c};
    }
    return choices;
}();
int get_widescreen() {
    return port_options.widescreen;
}
void set_widescreen(int shape) {
    port_live_set(PORT_LIVE_WIDESCREEN, shape);
}
bool widescreen_overridden() {
    return port_options.widescreen != port_settings.widescreen;
}

// (widest first; a value is port/widescreen.h's PORT_HUD_, an area is one entry there)
const std::array<Choice, PORT_HUD_COUNT> hud_areas = [] {
    constexpr int order[PORT_HUD_COUNT] = {PORT_HUD_EDGES, PORT_HUD_21_9, PORT_HUD_16_9, PORT_HUD_CENTRED};
    std::array<Choice, PORT_HUD_COUNT> choices{};
    for (size_t i = 0; i < choices.size(); i++) {
        choices[i] = {port_hud_area(order[i])->label, order[i]};
    }
    return choices;
}();
bool widescreen_on() {
    return port_widescreen() != 0;
}
int get_hud() {
    return port_options.widescreen_hud;
}
void set_hud(int area) {
    port_settings.widescreen_hud = port_options.widescreen_hud = area;
    changed();
}

const Choice scalings[] = {
    {"Nearest", PORT_SCALING_SHARP}, {"Bilinear", PORT_SCALING_SMOOTH}, {"Bicubic", PORT_SCALING_BEST}};
int get_scaling() {
    return port_settings.scaling;
}
void set_scaling(int scaling) {
    port_settings.scaling = scaling;
    port_settings.smooth = scaling != PORT_SCALING_SHARP;
    changed();
}
bool scaling_overridden() {
    return port_options.present_scaling >= 0 && port_options.present_scaling != port_settings.scaling;
}

const Choice frame_rates[] = {{"30", 30},   {"40", 40},   {"45", 45},   {"60", 60},   {"120", 120},
                              {"144", 144}, {"165", 165}, {"240", 240},
                              {"Refresh Rate", PORT_FRAME_RATE_MONITOR}, {"Unlocked", PORT_FRAME_RATE_UNLOCKED}};
int get_frame_rate() {
    return port_options.frame_rate;
}
void set_frame_rate(int rate) {
    port_live_set(PORT_LIVE_FRAME_RATE, rate);
}
void describe_frame_rate(int rate, char *out, size_t size) {
    if (rate == PORT_FRAME_RATE_MONITOR) {
        std::snprintf(out, size, port_own_text("Refresh Rate (%d Hz)"), port_frame_rate_hz());
    } else if (rate == PORT_FRAME_RATE_UNLOCKED) {
        std::snprintf(out, size, port_own_text("Unlocked (%.0f FPS)"), port_video_pictures_per_second());
    } else {
        out[0] = 0; // (the choice's label)
        (void)size;
    }
}
bool frame_rate_overridden() {
    return port_options.frame_rate != port_settings.frame_rate;
}

// VSync, adaptive sync and unlocked's tearing as one choice; settings.json keeps the three as they were
enum Sync { SYNC_OFF, SYNC_VSYNC, SYNC_ADAPTIVE };
const Choice syncs[] = {{"Off", SYNC_OFF}, {"On", SYNC_VSYNC}, {"Adaptive", SYNC_ADAPTIVE}};
int get_sync() {
    if (port_options.adaptive_sync) {
        return SYNC_ADAPTIVE;
    }
    if (port_options.frame_rate == PORT_FRAME_RATE_UNLOCKED) {
        return port_options.tearing ? SYNC_OFF : SYNC_VSYNC;
    }
    return port_settings.vsync ? SYNC_VSYNC : SYNC_OFF;
}
void set_sync(int sync) {
    PortSettings &s = port_settings;
    s.adaptive_sync = port_options.adaptive_sync = sync == SYNC_ADAPTIVE;
    if (sync != SYNC_ADAPTIVE) {
        s.vsync = sync == SYNC_VSYNC;
        s.tearing = port_options.tearing = sync == SYNC_OFF;
    }
    port_video_apply_settings();
    changed();
}
bool sync_overridden() {
    return port_options.adaptive_sync != port_settings.adaptive_sync;
}

int get_fps() {
    return port_options.show_fps != 0;
}
void set_fps(int on) {
    port_settings.show_fps = port_options.show_fps = on;
    changed();
}

void run_setup() {
    port_player_ui_run_setup(); // (when the menu closes: port/ui/player_ui.cpp)
}

// (in port/screen_shader.h's order: a shader is one entry there)
const std::array<Choice, PORT_SCREEN_COUNT> screen_shaders = [] {
    std::array<Choice, PORT_SCREEN_COUNT> choices{};
    for (int s = 0; s < PORT_SCREEN_COUNT; s++) {
        choices[size_t(s)] = {port_screen_shader(s)->label, s};
    }
    return choices;
}();
int get_screen_shader() {
    return port_video_screen_shader();
}
void set_screen_shader(int shader) {
    port_settings.screen_shader = shader;
    port_options.screen_shader = -1; // (the menu's choice over --screen-shader's from here)
    changed();
}
bool screen_shader_overridden() {
    return port_options.screen_shader >= 0 && port_options.screen_shader != port_settings.screen_shader;
}
bool no_screen_shader() {
    return port_video_screen_shader() == PORT_SCREEN_OFF;
}
bool hyllian_shown() {
    return port_video_screen_shader() == PORT_SCREEN_CRT_HYLLIAN;
}
const Choice crt_masks[] = {{"None", PORT_CRT_MASK_NONE},         {"Aperture Grille", PORT_CRT_MASK_APERTURE},
                            {"Aperture Grille 4K", PORT_CRT_MASK_APERTURE_4K}, {"Slot Mask", PORT_CRT_MASK_SLOT},
                            {"Slot Mask 4K", PORT_CRT_MASK_SLOT_4K}, {"Dot Mask", PORT_CRT_MASK_DOT},
                            {"Dot Mask 4K", PORT_CRT_MASK_DOT_4K},   {"TV Shadow Mask", PORT_CRT_MASK_TV}};
int get_crt_mask() {
    return port_settings.crt_mask;
}
void set_crt_mask(int mask) {
    port_settings.crt_mask = mask;
    changed();
}
int get_crt_curvature() {
    return port_settings.crt_curvature != 0;
}
void set_crt_curvature(int on) {
    port_settings.crt_curvature = on;
    changed();
}
int get_crt_scanlines() {
    return port_settings.crt_scanlines;
}
void set_crt_scanlines(int percent) {
    port_settings.crt_scanlines = percent;
    changed();
}
int get_crt_brightness() {
    return port_settings.crt_brightness;
}
void set_crt_brightness(int percent) {
    port_settings.crt_brightness = percent;
    changed();
}
void describe_percent(int percent, char *out, size_t size) {
    std::snprintf(out, size, "%d%%", percent);
}

// ---- Retro (PORT_SCREEN_RETRO): the picture as a smaller, shallower screen shows it, each part a setting -----------
bool retro_shown() {
    return port_video_screen_shader() == PORT_SCREEN_RETRO;
}

const Choice retro_dithers[] = {{"Off", PORT_RETRO_DITHER_NONE},
                                {"Bayer 2 x 2", PORT_RETRO_DITHER_BAYER2},
                                {"Bayer 4 x 4", PORT_RETRO_DITHER_BAYER4},
                                {"Bayer 8 x 8", PORT_RETRO_DITHER_BAYER8},
                                {"Noise", PORT_RETRO_DITHER_NOISE}};
const Choice retro_tints[] = {{"None", PORT_RETRO_TINT_NONE},
                              {"Sepia", PORT_RETRO_TINT_SEPIA},
                              {"Green", PORT_RETRO_TINT_GREEN},
                              {"Amber", PORT_RETRO_TINT_AMBER},
                              {"Cold", PORT_RETRO_TINT_COLD},
                              {"Purple", PORT_RETRO_TINT_PURPLE},
                              {"Blue", PORT_RETRO_TINT_BLUE},
                              {"Red", PORT_RETRO_TINT_RED},
                              {"Pink", PORT_RETRO_TINT_PINK}};
const Choice retro_depths[] = {{"1 bit (2)", 1}, {"2 bit (4)", 2}, {"3 bit (8)", 3}, {"4 bit (16)", 4},
                               {"5 bit (32)", 5}, {"6 bit (64)", 6}, {"7 bit (128)", 7}, {"8 bit (256)", 8}};
int get_retro_pixels() {
    return port_settings.retro_pixels;
}
void set_retro_pixels(int pixels) {
    port_settings.retro_pixels = pixels;
    changed();
}
int get_retro_bits() {
    return port_settings.retro_bits;
}
void set_retro_bits(int bits) {
    port_settings.retro_bits = bits;
    changed();
}
int get_retro_dither() {
    return port_settings.retro_dither;
}
void set_retro_dither(int dither) {
    port_settings.retro_dither = dither;
    changed();
}
int get_retro_dither_amount() {
    return port_settings.retro_dither_amount;
}
void set_retro_dither_amount(int percent) {
    port_settings.retro_dither_amount = percent;
    changed();
}
int get_retro_gray() {
    return port_settings.retro_gray != 0;
}
void set_retro_gray(int on) {
    port_settings.retro_gray = on;
    changed();
}
int get_retro_tint() {
    return port_settings.retro_tint;
}
void set_retro_tint(int tint) {
    port_settings.retro_tint = tint;
    changed();
}
int get_retro_gamma() {
    return port_settings.retro_gamma;
}
void set_retro_gamma(int percent) {
    port_settings.retro_gamma = percent;
    changed();
}
int get_retro_contrast() {
    return port_settings.retro_contrast;
}
void set_retro_contrast(int percent) {
    port_settings.retro_contrast = percent;
    changed();
}
int get_retro_saturation() {
    return port_settings.retro_saturation;
}
void set_retro_saturation(int percent) {
    port_settings.retro_saturation = percent;
    changed();
}
int get_retro_scanlines() {
    return port_settings.retro_scanlines;
}
void set_retro_scanlines(int percent) {
    port_settings.retro_scanlines = percent;
    changed();
}
int get_retro_curvature() {
    return port_settings.retro_curvature != 0;
}
void set_retro_curvature(int on) {
    port_settings.retro_curvature = on;
    changed();
}
int get_retro_vignette() {
    return port_settings.retro_vignette;
}
void set_retro_vignette(int percent) {
    port_settings.retro_vignette = percent;
    changed();
}
int get_retro_brightness() {
    return port_settings.retro_brightness;
}
void set_retro_brightness(int percent) {
    port_settings.retro_brightness = percent;
    changed();
}
int get_retro_vhs_chroma() {
    return port_settings.retro_vhs_chroma;
}
void set_retro_vhs_chroma(int pixels) {
    port_settings.retro_vhs_chroma = pixels;
    changed();
}
int get_retro_vhs_wobble() {
    return port_settings.retro_vhs_wobble;
}
void set_retro_vhs_wobble(int percent) {
    port_settings.retro_vhs_wobble = percent;
    changed();
}
int get_retro_vhs_noise() {
    return port_settings.retro_vhs_noise;
}
void set_retro_vhs_noise(int percent) {
    port_settings.retro_vhs_noise = percent;
    changed();
}
int get_retro_vhs_cut() {
    return port_settings.retro_vhs_cut;
}
void set_retro_vhs_cut(int percent) {
    port_settings.retro_vhs_cut = percent;
    changed();
}
int get_retro_vhs_slip() {
    return port_settings.retro_vhs_slip;
}
void set_retro_vhs_slip(int percent) {
    port_settings.retro_vhs_slip = percent;
    changed();
}
int get_retro_vhs_bars() {
    return port_settings.retro_vhs_bars;
}
void set_retro_vhs_bars(int percent) {
    port_settings.retro_vhs_bars = percent;
    changed();
}

// The presets: a whole look at once, which the rows below then change (so a preset is chosen again by choosing it)
/* Every value a preset sets, tape's faults included: a preset that leaves one out would keep whatever the last
   look left there, so each one says all of them, and 0 means the tape's fault is off. */
struct RetroPreset {
    const char *label;
    int pixels, bits, dither, dither_amount, gray, tint, gamma, contrast, saturation, scanlines, curvature, vignette,
        brightness;
    int vhs_chroma, vhs_wobble, vhs_noise, vhs_cut, vhs_slip, vhs_bars;
};
const RetroPreset retro_presets[] = {
    {"Custom", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, /* (nothing: the rows as they are) */
    {"Queen's Domain", 1, 4, PORT_RETRO_DITHER_BAYER4, 100, 0, PORT_RETRO_TINT_NONE, 100, 108, 100, 0, 0, 0, 100, 0, 0,
     0, 0, 0, 0},
    {"CRT", 1, 6, PORT_RETRO_DITHER_BAYER4, 100, 0, PORT_RETRO_TINT_NONE, 110, 105, 105, 65, 1, 25, 112, 0, 0, 0, 0,
     0, 0},
    {"VHS", 1, 7, PORT_RETRO_DITHER_BAYER4, 35, 0, PORT_RETRO_TINT_NONE, 105, 102, 105, 20, 0, 10, 100, 3, 60, 45, 60, 30, 40},
    {"PS1", 1, 5, PORT_RETRO_DITHER_BAYER4, 55, 0, PORT_RETRO_TINT_NONE, 100, 100, 100, 0, 0, 0, 100, 0, 0, 0, 0, 0, 0},
    {"Game Boy", 1, 2, PORT_RETRO_DITHER_BAYER8, 100, 1, PORT_RETRO_TINT_GREEN, 140, 105, 100, 0, 0, 0, 110, 0, 0, 0,
     0, 0, 0},
    {"Amber Terminal", 1, 2, PORT_RETRO_DITHER_BAYER8, 100, 1, PORT_RETRO_TINT_AMBER, 140, 110, 100, 0, 0, 10, 110, 0, 0,
     0, 0, 0, 0},
    {"1-Bit", 1, 1, PORT_RETRO_DITHER_BAYER8, 100, 1, PORT_RETRO_TINT_NONE, 110, 115, 100, 0, 0, 0, 100, 0, 0, 0, 0,
     0, 0},
};
int get_retro_preset() {
    const PortSettings &s = port_settings;
    for (size_t i = 1; i < std::size(retro_presets); i++) {
        const RetroPreset &p = retro_presets[i];
        if (s.retro_pixels == p.pixels && s.retro_bits == p.bits && s.retro_dither == p.dither &&
            s.retro_dither_amount == p.dither_amount && (s.retro_gray != 0) == (p.gray != 0) &&
            s.retro_tint == p.tint && s.retro_gamma == p.gamma && s.retro_contrast == p.contrast &&
            s.retro_saturation == p.saturation && s.retro_scanlines == p.scanlines &&
            (s.retro_curvature != 0) == (p.curvature != 0) && s.retro_vignette == p.vignette &&
            s.retro_brightness == p.brightness && s.retro_vhs_chroma == p.vhs_chroma &&
            s.retro_vhs_wobble == p.vhs_wobble && s.retro_vhs_noise == p.vhs_noise &&
            s.retro_vhs_cut == p.vhs_cut && s.retro_vhs_slip == p.vhs_slip && s.retro_vhs_bars == p.vhs_bars) {
            return int(i);
        }
    }
    return 0;
}
void set_retro_preset(int preset) {
    if (preset <= 0 || size_t(preset) >= std::size(retro_presets)) {
        return; // (Custom: the rows as they are)
    }
    const RetroPreset &p = retro_presets[preset];
    PortSettings &s = port_settings;
    s.retro_pixels = p.pixels;
    s.retro_bits = p.bits;
    s.retro_dither = p.dither;
    s.retro_dither_amount = p.dither_amount;
    s.retro_gray = p.gray;
    s.retro_tint = p.tint;
    s.retro_gamma = p.gamma;
    s.retro_contrast = p.contrast;
    s.retro_saturation = p.saturation;
    s.retro_scanlines = p.scanlines;
    s.retro_curvature = p.curvature;
    s.retro_vignette = p.vignette;
    s.retro_brightness = p.brightness;
    s.retro_vhs_chroma = p.vhs_chroma;
    s.retro_vhs_wobble = p.vhs_wobble;
    s.retro_vhs_noise = p.vhs_noise;
    s.retro_vhs_cut = p.vhs_cut;
    s.retro_vhs_slip = p.vhs_slip;
    s.retro_vhs_bars = p.vhs_bars;
    changed();
}
// (the preset row's choices: the presets' labels, a value its place)
const std::array<Choice, std::size(retro_presets)> retro_preset_choices = [] {
    std::array<Choice, std::size(retro_presets)> choices{};
    for (size_t i = 0; i < choices.size(); i++) {
        choices[i] = {retro_presets[i].label, int(i)};
    }
    return choices;
}();

int get_interlaced_menus() {
    return port_options.interlaced_menus != 0;
}
void set_interlaced_menus(int on) {
    port_settings.interlaced_menus = port_options.interlaced_menus = on;
    changed();
}
bool interlaced_menus_overridden() {
    return port_options.interlaced_menus != port_settings.interlaced_menus;
}

// HDR (port/hdr.h; the window's side: port/present_vk.h)
int hdr_window() {
#ifdef KF4_HAVE_VULKAN_PRESENTER
    return port_vk_hdr_state();
#else
    return PORT_VK_HDR_NOT_OFFERED;
#endif
}
bool hdr_can() {
    return port_options.renderer == PORT_RENDERER_SCENE && hdr_window() != PORT_VK_HDR_NOT_OFFERED;
}
int get_hdr() {
    return port_options.hdr;
}
void set_hdr(int on) {
    port_live_set(PORT_LIVE_HDR, on);
}
bool hdr_overridden() {
    return port_options.hdr != port_settings.hdr;
}
const char *hdr_note() {
    switch (hdr_window()) {
    case PORT_VK_HDR_NOT_OFFERED:
        return "This screen or system doesn't offer HDR.";
    case PORT_VK_HDR_NO_ROOM:
        return "Normal white is as bright as this screen gets now, so nothing can shine brighter. Turn Picture "
               "Brightness down.";
    case PORT_VK_HDR_SCREEN_OFF:
        return "No HDR on this screen now. Turn HDR on in your system's display settings. If it is on, turn the SDR "
               "brightness there down.";
    default:
        return "";
    }
}
bool hdr_on() {
    return port_options.hdr && hdr_can();
}
int get_hdr_white() {
    return port_settings.hdr_white;
}
void set_hdr_white(int nits) {
    port_settings.hdr_white = nits;
    changed();
}
void describe_nits(int nits, char *out, size_t size) {
    std::snprintf(out, size, port_own_text("%d nits"), nits);
}
const Choice hdr_peaks[] = {{"", 0},    {"", 400},  {"", 500},  {"", 600},  {"", 800}, {"", 1000},
                            {"", 1250}, {"", 1500}, {"", 2000}, {"", 3000}, {"", 4000}};
int get_hdr_peak() {
    return port_settings.hdr_peak;
}
void set_hdr_peak(int nits) {
    port_settings.hdr_peak = nits;
    changed();
}
void describe_hdr_peak(int nits, char *out, size_t size) {
    if (nits > 0) {
        describe_nits(nits, out, size);
        return;
    }
    std::snprintf(out, size, "%s", port_own_text("Auto"));
}

const Choice gammas[] = {{"Auto", PORT_GAMMA_AUTO}, {"2.2", PORT_GAMMA_MONITOR}, {"2.4", PORT_GAMMA_CRT}};
int get_gamma() {
    return port_settings.gamma;
}
void set_gamma(int gamma) {
    port_live_set(PORT_LIVE_GAMMA, gamma);
}

const SettingRow display_rows[] = {
    {"Window", "", RowKind::heading},
    {"Fullscreen", "Borderless, at the screen's resolution. F11 also switches it.", RowKind::toggle, on_off, {},
     get_fullscreen, set_fullscreen},
    {"Window Size",
     "The window's size when not fullscreen. The width follows Widescreen (16:9 with Fill Screen). The window can "
     "also be resized by dragging its edges.",
     RowKind::choice, window_size_choices, {}, get_window_size, set_window_size, nullptr, describe_window_size, nullptr,
     windowed},
    {"Picture", "", RowKind::heading},
    {"Widescreen",
     "Shows more at the sides. Menus and messages stay 4:3.\nFill Screen: the shape of your window or screen, with "
     "no black bars.",
     RowKind::choice, widescreen_shapes, {}, get_widescreen, set_widescreen, nullptr, nullptr, nullptr, nullptr,
     widescreen_overridden},
    {"HUD Area",
     "Where the health and magic bars, quick slots, minimap and FPS counter sit in widescreen: at the screen's edges, "
     "or nearer the middle on a very wide screen. 4:3 keeps them beside the menus.",
     RowKind::choice, hud_areas, {}, get_hud, set_hud, nullptr, nullptr, widescreen_on},
    {"Stretch to Window", "Off: the picture keeps its shape, with black bars where the window's differs.\nOn: "
     "stretched to fill the window.", RowKind::toggle, on_off, {}, get_stretch, set_stretch},
    {"Scaling Filter",
     "How the picture is scaled to the window.\nNearest: blocky pixels.\nBilinear: smooth.\nBicubic: sharp "
     "edges, clean downscaling.",
     RowKind::choice, scalings, {}, get_scaling, set_scaling, nullptr, nullptr, nullptr, no_screen_shader,
     scaling_overridden},
    {"Gamma",
     "How dark the shadows are. White stays the same.\n2.2: as on PC monitors.\n2.4: darker, as on the CRT TVs the game "
     "was made for.\nAuto: 2.4 with HDR on, 2.2 with it off.",
     RowKind::choice, gammas, {}, get_gamma, set_gamma},
    {"Frame Rate", "", RowKind::heading},
    {"Frame Rate",
     "30 FPS is the original. Higher rates add interpolated frames; game logic stays at 30 FPS.\n40 is even on a 120 Hz "
     "screen, 45 on a 90 Hz one (Steam Deck OLED).",
     RowKind::choice, frame_rates, {}, get_frame_rate, set_frame_rate, nullptr, describe_frame_rate, nullptr, nullptr,
     frame_rate_overridden},
    {"Vertical Sync",
     "Off: can tear.\nOn: waits for the screen's refresh.\nAdaptive: FreeSync or G-Sync (must be on in your system's "
     "display settings too).",
     RowKind::choice, syncs, {}, get_sync, set_sync, nullptr, nullptr, nullptr, nullptr, sync_overridden},
    {"FPS Counter", "Top right corner. F3 shows and hides it in play.", RowKind::toggle, on_off, {}, get_fps,
     set_fps},
    {"HDR", "", RowKind::heading},
    {"HDR",
     "For HDR screens: fire, lava and magic shine brighter than white, as bright as the game works them out. The PS2 cut "
     "that light off. HDR must be on in your system's display settings too.",
     RowKind::toggle, on_off, {}, get_hdr, set_hdr, nullptr, nullptr, nullptr, hdr_can, hdr_overridden, hdr_note},
    {"Picture Brightness", "How bright normal white is. The rest of the picture follows it.", RowKind::number, {},
     {PORT_HDR_WHITE_LEAST, PORT_HDR_WHITE_MOST, 20}, get_hdr_white, set_hdr_white, nullptr, describe_nits, hdr_on},
    {"Peak Brightness", "The brightest your screen can show. Auto: what the screen reports.", RowKind::choice, hdr_peaks,
     {}, get_hdr_peak, set_hdr_peak, nullptr, describe_hdr_peak, hdr_on},
    {"Screen", "", RowKind::heading},
    {"Screen Shader",
     "Draws the picture the way a CRT TV shows it. Replaces the Scaling Filter.\nScanlines: dark gaps between "
     "lines.\nCRT: scanlines and a phosphor grille.\nCurved CRT: the same on a curved screen.\nHyllian CRT: the most "
     "detailed, with its own settings below.\nRetro: the picture as a smaller, shallower screen shows it, with every "
     "part its own setting below (pixels, colour depth, dithering, tint).",
     RowKind::choice, screen_shaders, {}, get_screen_shader, set_screen_shader, nullptr, nullptr, nullptr, nullptr,
     screen_shader_overridden},
    {"CRT", "", RowKind::heading, {}, {}, nullptr, nullptr, nullptr, nullptr, hyllian_shown},
    {"Phosphor Mask",
     "The pattern of red, green and blue dots on the screen. The 4K masks are larger, for 4K screens.",
     RowKind::choice, crt_masks, {}, get_crt_mask, set_crt_mask, nullptr, nullptr, hyllian_shown},
    {"Curvature", "A rounded screen with dark corners.", RowKind::toggle, on_off, {}, get_crt_curvature,
     set_crt_curvature, nullptr, nullptr, hyllian_shown},
    {"Scanline Strength", "How dark the gaps between lines are.", RowKind::number, {}, {0, 100, 4},
     get_crt_scanlines, set_crt_scanlines, nullptr, describe_percent, hyllian_shown},
    {"Brightness", "Light added back for what the mask and scanlines take away.", RowKind::number, {}, {100, 200, 5},
     get_crt_brightness, set_crt_brightness, nullptr, describe_percent, hyllian_shown},
    {"Retro", "", RowKind::heading, {}, {}, nullptr, nullptr, nullptr, nullptr, retro_shown},
    {"Preset", "A whole look at once. Change any row below after.",
     RowKind::choice, retro_preset_choices, {}, get_retro_preset, set_retro_preset, nullptr, nullptr, nullptr,
     retro_shown},
    {"Pixel Size",
     "How many of the game's pixels a block is. 1: the game's own pixels, as the PS2 drew them; 2 and up: coarser, "
     "for a smaller screen's look.",
     RowKind::number, {}, {1, 8, 1}, get_retro_pixels, set_retro_pixels, nullptr, nullptr, retro_shown},
    {"Colour Depth", "The levels each colour channel has, from 2 (1 bit) to 256 (8 bits, the picture's own).",
     RowKind::choice, retro_depths, {}, get_retro_bits, set_retro_bits, nullptr, nullptr, retro_shown},
    {"Dithering",
     "How the shades between two levels are split between them.\nBayer: a grid of dots, the classic look.\nNoise: a "
     "grain instead, with no grid.",
     RowKind::choice, retro_dithers, {}, get_retro_dither, set_retro_dither, nullptr, nullptr, retro_shown},
    {"Dither Strength", "How much of the dither pattern; less is a cleaner, more banded picture.",
     RowKind::number, {}, {0, 100, 5}, get_retro_dither_amount, set_retro_dither_amount, nullptr, describe_percent,
     retro_shown},
    {"Grayscale", "Black and white, before the tint.", RowKind::toggle, on_off, {}, get_retro_gray, set_retro_gray,
     nullptr, nullptr, retro_shown},
    {"Tint",
     "A colour laid over the picture: a sepia photograph, a green or amber monitor, a cold night, or a purple, "
     "blue, red or pink one.",
     RowKind::choice, retro_tints, {}, get_retro_tint, set_retro_tint, nullptr, nullptr, retro_shown},
    {"Contrast", "More contrast pushes the shades apart; less draws them together.", RowKind::number, {}, {50, 200, 5},
     get_retro_contrast, set_retro_contrast, nullptr, describe_percent, retro_shown},
    {"Gamma", "Above 100% brightens the middle shades; below darkens them.", RowKind::number, {}, {50, 200, 5},
     get_retro_gamma, set_retro_gamma, nullptr, describe_percent, retro_shown},
    {"Colour", "How much colour the picture keeps: 0 grey, 100 the picture's own, 200 twice.", RowKind::number, {},
     {0, 200, 5}, get_retro_saturation, set_retro_saturation, nullptr, describe_percent, retro_shown},
    {"Scanlines", "The dark gaps between the game's lines.", RowKind::number, {}, {0, 100, 4}, get_retro_scanlines,
     set_retro_scanlines, nullptr, describe_percent, retro_shown},
    {"Curvature", "A rounded screen with dark corners.", RowKind::toggle, on_off, {}, get_retro_curvature,
     set_retro_curvature, nullptr, nullptr, retro_shown},
    {"Vignette", "Dark corners.", RowKind::number, {}, {0, 100, 4}, get_retro_vignette, set_retro_vignette, nullptr,
     describe_percent, retro_shown},
    {"Brightness", "Light added back for what the dither and scanlines take away.", RowKind::number, {}, {100, 200, 5},
     get_retro_brightness, set_retro_brightness, nullptr, describe_percent, retro_shown},
    {"VHS", "", RowKind::heading, {}, {}, nullptr, nullptr, nullptr, nullptr, retro_shown},
    {"Chroma Shift",
     "How far the colour comes apart from the picture at its edges, in game pixels: red one way, blue the other.",
     RowKind::number, {}, {0, 8, 1}, get_retro_vhs_chroma, set_retro_vhs_chroma, nullptr, nullptr, retro_shown},
    {"Wobble", "A slow wave down the picture, swaying it sideways, as a tape's track does.",
     RowKind::number, {}, {0, 100, 5}, get_retro_vhs_wobble, set_retro_vhs_wobble, nullptr, describe_percent, retro_shown},
    {"Tape Noise", "The bright dashes and streaks of a worn tape, over the picture.",
     RowKind::number, {}, {0, 100, 5}, get_retro_vhs_noise, set_retro_vhs_noise, nullptr, describe_percent, retro_shown},
    {"Tracking", "A band of tracking noise that drifts up the picture, its lines pulled sideways.",
     RowKind::number, {}, {0, 100, 5}, get_retro_vhs_cut, set_retro_vhs_cut, nullptr, describe_percent, retro_shown},
    {"Slip", "How far the picture jumps up now and then, as a cassette's picture does.",
     RowKind::number, {}, {0, 100, 5}, get_retro_vhs_slip, set_retro_vhs_slip, nullptr, describe_percent, retro_shown},
    {"Head Switch", "The ragged strip of noise along the bottom, where the head changes over.",
     RowKind::number, {}, {0, 100, 5}, get_retro_vhs_bars, set_retro_vhs_bars, nullptr, describe_percent, retro_shown},
    {"Interlaced Menus",
     "Shows the menus, title and logos as the PS2 sends them to a TV: one field at a time, each a line apart. For a "
     "CRT; on a flat screen they shimmer.",
     RowKind::toggle, on_off, {}, get_interlaced_menus, set_interlaced_menus, nullptr, nullptr, nullptr, nullptr,
     interlaced_menus_overridden},
    {"Setup", "", RowKind::heading},
    {"Run Setup Again", "Opens the first-start setup. Cancel on its first page restores your previous settings.",
     RowKind::action, {}, {}, nullptr, nullptr, run_setup},
};

// ---- Graphics -------------------------------------------------------------------------------------------------------
int get_fov() {
    return port_options.fov;
}
void set_fov(int fov) {
    port_settings.fov = port_options.fov = fov;
    changed();
}
void describe_fov(int fov, char *out, size_t size) {
    if (fov == 64) {
        std::snprintf(out, size, "64 (default)");
    } else {
        std::snprintf(out, size, "%d", fov);
    }
}
bool fov_overridden() {
    return port_options.fov != port_settings.fov;
}

bool pc_renderer() {
    return port_options.renderer != PORT_RENDERER_GS;
}
const Choice scales[] = {{"Auto", 0}, {"1x (640 x 448)", 1}, {"2x (1280 x 896)", 2}, {"3x (1920 x 1344)", 3},
                         {"4x (2560 x 1792)", 4}};
int get_scale() {
    return port_options.native_scale;
}
void set_scale(int scale) {
    port_live_set(PORT_LIVE_NATIVE_SCALE, scale);
}
void describe_scale(int scale, char *out, size_t size) {
    if (scale >= 1) {
        std::snprintf(out, size, "%dx (%d x %d)", scale, 640 * scale, 448 * scale); // (no words)
    } else {
        std::snprintf(out, size, port_own_text("Auto (%dx)"), port_gs_native_scale());
    }
}

// (in port/antialias.h's order: a method is one entry there)
const std::array<Choice, PORT_AA_COUNT> antialiases = [] {
    std::array<Choice, PORT_AA_COUNT> choices = {};
    for (int m = 0; m < PORT_AA_COUNT; m++) {
        choices[size_t(m)] = {port_antialias(m)->label, m};
    }
    return choices;
}();
int get_antialias() {
    return port_options.antialias;
}
void set_antialias(int method) {
    port_live_set(PORT_LIVE_ANTIALIAS, method);
}
bool antialias_overridden() {
    return port_options.antialias != port_settings.antialias;
}

int get_sharpen() {
    return int(std::lround(port_settings.sharpen * 100.0f));
}
void set_sharpen(int percent) {
    port_settings.sharpen = float(percent) / 100.0f;
    changed();
}
void describe_sharpen(int percent, char *out, size_t size) {
    if (percent > 0) {
        std::snprintf(out, size, "%d%%", percent);
    } else {
        std::snprintf(out, size, "Off");
    }
}

// (gsn.h's GSN_FONT_*)
const Choice fonts[] = {{"IPA Mincho", 1}, {"Original", 0}};
int get_font() {
    return port_options.font;
}
void set_font(int font) {
    port_live_set(PORT_LIVE_FONT, font);
}
bool font_overridden() {
    return port_options.font != port_settings.font;
}

// (gsn.h's GSN_GLYPHS_*, and platform.h's PORT_GLYPHS_AUTO)
const Choice glyph_styles[] = {
    {"Auto", PORT_GLYPHS_AUTO}, {"Original", 0}, {"PlayStation", 1}, {"Xbox", 2}, {"GameCube", 4}, {"Wii", 5},
    {"Keyboard", 3}};
int get_glyphs() {
    return port_options.glyphs;
}
void set_glyphs(int glyphs) {
    port_live_set(PORT_LIVE_GLYPHS, glyphs);
}
bool glyphs_overridden() {
    return port_options.glyphs != port_settings.glyphs;
}

// (port_options.native_aniso: 1 off, 2 to 16 taps)
const Choice anisotropies[] = {{"Off", 1}, {"2x", 2}, {"4x", 4}, {"8x", 8}, {"16x", 16}};
int get_aniso() {
    return port_options.native_aniso;
}
void set_aniso(int taps) {
    port_gs_set_native_aniso(taps);
    port_settings.native_aniso = port_options.native_aniso;
    changed();
}

// (port_options.native_lod: 0 the PS2's mipmap levels, 1 the level for the resolution, 2 the whole texture)
const Choice texture_lods[] = {{"PS2", 0}, {"Auto", 1}, {"Highest", 2}};
int get_texture_lod() {
    return port_options.native_lod;
}
void set_texture_lod(int lod) {
    port_gs_set_native_lod(lod);
    port_settings.native_lod = lod;
    changed();
}

// In a player build only 1x can be chosen; the others are dimmed (port_draw_distance_locked)
bool distance_unlocked() {
    return !port_draw_distance_locked();
}
const Choice distances[] = {{"1x", PORT_DRAW_DISTANCE_1},
                            {"1.5x", PORT_DRAW_DISTANCE_1_5, distance_unlocked},
                            {"2x", PORT_DRAW_DISTANCE_2, distance_unlocked},
                            {"4x", PORT_DRAW_DISTANCE_4, distance_unlocked},
                            {"No fog", PORT_DRAW_DISTANCE_MAX, distance_unlocked}};
const char *distance_note() {
    return port_draw_distance_locked() && !port_options.draw_distance_forced
               ? "The longer distances are not ready yet: this release draws 1x."
               : nullptr;
}
int get_distance() {
    return port_options.draw_distance;
}
void set_distance(int distance) {
    port_live_set(PORT_LIVE_DRAW_DISTANCE, distance);
}
bool distance_overridden() {
    return port_options.draw_distance != port_settings.draw_distance;
}
bool distance_longer() {
    return port_options.draw_distance != PORT_DRAW_DISTANCE_1;
}
int get_sky_fog() {
    return port_options.draw_distance_sky != 0;
}
void set_sky_fog(int on) {
    port_settings.draw_distance_sky = port_options.draw_distance_sky = on;
    changed();
}

// (in port/fog.h's order: a mode is one entry there)
const std::array<Choice, PORT_FOG_COUNT> fogs = [] {
    std::array<Choice, PORT_FOG_COUNT> choices = {};
    for (int m = 0; m < PORT_FOG_COUNT; m++) {
        choices[size_t(m)] = {port_fog_mode(m)->label, m};
    }
    return choices;
}();
int get_fog() {
    return port_options.fog;
}
void set_fog(int mode) {
    port_live_set(PORT_LIVE_FOG, mode);
}
bool fog_overridden() {
    return port_options.fog != port_settings.fog;
}

// The volumetric fog's look (port/fog.h's PORT_FOG_LOOK_*: a slider is one entry there), shown under Fog while it is
// Volumetric; live (port_set_fog_look), kept in settings.json
bool fog_volumetric() {
    return port_options.renderer == PORT_RENDERER_SCENE && port_options.fog == PORT_FOG_VOLUMETRIC;
}
template <int field> int get_fog_look() {
    return port_settings.fog_look[field];
}
template <int field> void set_fog_look(int value) {
    port_settings.fog_look[field] = port_fog_look_clamped(field, value);
    port_set_fog_look(field, port_settings.fog_look[field]);
    changed();
}
void describe_fog_percent(int value, char *out, size_t size) {
    std::snprintf(out, size, "%d%%", value);
}
void describe_fog_off_percent(int value, char *out, size_t size) {
    if (value > 0) {
        std::snprintf(out, size, "%d%%", value);
    } else {
        std::snprintf(out, size, "Off");
    }
}
void reset_fog_look() {
    for (int field = 0; field < PORT_FOG_LOOK_COUNT; field++) {
        port_settings.fog_look[field] = port_fog_look_field(field)->standard;
        port_set_fog_look(field, port_settings.fog_look[field]);
    }
    changed();
}
template <int field>
SettingRow fog_look_row(const char *help, void (*describe)(int, char *, size_t)) {
    const PortFogLookField *f = port_fog_look_field(field);
    return {f->label, help, RowKind::number, {}, {f->low, f->high, f->step}, get_fog_look<field>, set_fog_look<field>,
            nullptr, describe, fog_volumetric};
}

const Choice skies[] = {{"Modern", PORT_SKY_MODERN}, {"PS2", PORT_SKY_PS2}};
int get_sky() {
    return port_options.native_sky;
}
void set_sky(int sky) {
    port_live_set(PORT_LIVE_SKY, sky);
}
bool sky_overridden() {
    return port_options.native_sky != port_settings.native_sky;
}

int get_reflection_clip() {
    return port_options.reflection_clip != 0;
}
void set_reflection_clip(int on) {
    port_settings.reflection_clip = port_options.reflection_clip = on;
    changed();
}
bool reflection_clip_overridden() {
    return port_options.reflection_clip != port_settings.reflection_clip;
}

int get_arachnophobia() {
    return port_options.arachnophobia != 0;
}
void set_arachnophobia(int on) {
    port_live_set(PORT_LIVE_ARACHNOPHOBIA, on);
}
bool arachnophobia_overridden() {
    return port_options.arachnophobia != port_settings.arachnophobia;
}

// The PS2's TV picture fixes: on, the PC's picture; off, the PS2's. The flicker
// filter is the other way round: on is the PS2's own blur.
int get_deinterlace() {
    return port_options.deinterlace != 0;
}
void set_deinterlace(int on) {
    port_settings.deinterlace = port_options.deinterlace = on;
    changed();
}
bool deinterlace_overridden() {
    return port_options.deinterlace != port_settings.deinterlace;
}
int get_progressive() {
    return port_options.progressive != 0;
}
void set_progressive(int on) {
    port_settings.progressive = port_options.progressive = on;
    changed();
}
bool progressive_overridden() {
    return port_options.progressive != port_settings.progressive;
}
int get_whole_frame() {
    return port_options.whole_frame != 0;
}
void set_whole_frame(int on) {
    port_settings.whole_frame = port_options.whole_frame = on;
    changed();
}
bool whole_frame_overridden() {
    return port_options.whole_frame != port_settings.whole_frame;
}
int get_seamless_scroll() {
    return port_options.seamless_scroll != 0;
}
void set_seamless_scroll(int on) {
    port_settings.seamless_scroll = port_options.seamless_scroll = on;
    changed();
}
bool seamless_scroll_overridden() {
    return port_options.seamless_scroll != port_settings.seamless_scroll;
}
int get_flicker_filter() {
    return port_options.flicker_filter != 0;
}
void set_flicker_filter(int on) {
    port_settings.flicker_filter = port_options.flicker_filter = on;
    changed();
}
bool flicker_filter_overridden() {
    return port_options.flicker_filter != port_settings.flicker_filter;
}

// (port/scene_depth.h) The scene renderer's depth: settings.json's, which the renderer takes as it opens. Low to
// high, the cheapest first; the developers' unsettled is not among them (describe_scene_depth names it)
const Choice scene_depths[] = {{port_scene_depth(PORT_SCENE_DEPTH_GPU)->label, PORT_SCENE_DEPTH_GPU},
                               {port_scene_depth(PORT_SCENE_DEPTH_EXACT)->label, PORT_SCENE_DEPTH_EXACT}};
static_assert(std::size(scene_depths) == PORT_SCENE_DEPTH_COUNT - 1);
// (a mode the menu has no choice for, set in settings.json or by --scene-depth: its own label)
void describe_scene_depth(int mode, char *out, size_t size) {
    const PortSceneDepth *d = port_scene_depth(mode);
    if (mode == PORT_SCENE_DEPTH_UNSETTLED && d != nullptr) {
        std::snprintf(out, size, "%s", d->label);
    }
}
int get_scene_depth() {
    return port_settings.scene_depth;
}
void set_scene_depth(int mode) {
    port_settings.scene_depth = mode;
    changed();
}
bool scene_renderer() {
    return port_options.renderer == PORT_RENDERER_SCENE;
}
bool scene_depth_overridden() {
    return port_options.scene_depth_forced != 0;
}
const char *scene_depth_note() {
    if (port_options.scene_depth_forced || port_settings.scene_depth == port_options.scene_depth) {
        return nullptr;
    }
    static char note[96];
    const PortSceneDepth *now = port_scene_depth(port_options.scene_depth);
    std::snprintf(note, sizeof(note), port_own_text("Restart the game to use it. Now: %s."),
                  now ? port_own_text(now->label) : "?");
    return note;
}

const SettingRow graphics_rows[] = {
    {"Rendering", "", RowKind::heading},
    {"Internal Resolution",
     "A multiple of the PS2's 640 x 448.\nAuto: picked from the window's height (1080: 2x, 1440: 3x, 2160: 4x).",
     RowKind::choice, scales, {}, get_scale, set_scale, nullptr, describe_scale, pc_renderer},
    {"Anti-Aliasing", "FXAA: fastest, slightly soft.\nSMAA: sharper.\nSMAA T2x: less shimmer in motion.",
     RowKind::choice, antialiases, {}, get_antialias, set_antialias, nullptr, nullptr, pc_renderer, nullptr,
     antialias_overridden},
    {"Sharpening", "Applied after scaling to the window; brings back detail anti-aliasing softens.", RowKind::number,
     {}, {0, 100, 5}, get_sharpen, set_sharpen, nullptr, describe_sharpen, pc_renderer},
    {"Anisotropic Filtering",
     "Smooth, sharp textures on floors and walls seen at a grazing angle or far off, without shimmer.\nOff: as the PS2 "
     "draws them.",
     RowKind::choice, anisotropies, {}, get_aniso, set_aniso, nullptr, nullptr, pc_renderer},
    {"Texture LOD",
     "Which mipmap level textures use with distance.\nPS2: blurry far away at high resolutions.\nAuto: the level for "
     "this resolution.\nHighest: always the full texture; far surfaces can shimmer.\nWith anisotropic filtering on, "
     "the 3D's textures pick their own level.",
     RowKind::choice, texture_lods, {}, get_texture_lod, set_texture_lod, nullptr, nullptr, pc_renderer},
    {"Font", "IPA Mincho: sharp, in the same style.\nOriginal: blurry at high resolutions.",
     RowKind::choice, fonts, {}, get_font, set_font, nullptr, nullptr, pc_renderer, nullptr, font_overridden},
    {"Glyphs",
     "The buttons shown in the menus.\nAuto: those of what you used last, sharp: PlayStation, Xbox, GameCube, Wii or Keyboard."
     "\nOriginal: as on the disc; blurry at high resolutions.\nPlayStation: the same "
     "buttons, sharp.\nXbox and GameCube: A, B, X and Y.\nKeyboard: the keys and mouse buttons they are bound to.",
     RowKind::choice, glyph_styles, {}, get_glyphs, set_glyphs, nullptr, nullptr, pc_renderer, nullptr,
     glyphs_overridden},
    {"Depth",
     "Sets how the game draws thin layers on surfaces, such as moss on walls. The change applies at the next start."
     "\nHigh: The game draws the layers as the PS2 does. The graphics card does more work."
     "\nLow: The graphics card does less work. Layers can flicker or show dark marks, mostly at short range. Thin "
     "objects at long range, such as ladder rungs, can show bands.",
     RowKind::choice, scene_depths, {}, get_scene_depth, set_scene_depth, nullptr, describe_scene_depth,
     scene_renderer, nullptr, scene_depth_overridden, scene_depth_note},
    {"View", "", RowKind::heading},
    {"Field of View", "Horizontal, in degrees at 4:3. 64 is the PS2's.", RowKind::number, {}, {30, 120, 1}, get_fov,
     set_fov, nullptr, describe_fov, nullptr, nullptr, fov_overridden},
    {"World", "", RowKind::heading},
    {"Draw Distance", "How far the fog starts. 1x is the PS2's. No fog also removes some places' mist.",
     RowKind::choice, distances, {}, get_distance, set_distance, nullptr, nullptr, nullptr, nullptr,
     distance_overridden, distance_note},
    {"Fog", "PS2: as on the PS2.\nVolumetric: worked out for each pixel; thicker low down, and it drifts.",
     RowKind::choice, fogs, {}, get_fog, set_fog, nullptr, nullptr, scene_renderer, nullptr, fog_overridden},
    fog_look_row<PORT_FOG_LOOK_THICKNESS>("How much denser than the PS2's fog. 100% keeps each place's own amount.",
                                          describe_fog_percent),
    fog_look_row<PORT_FOG_LOOK_MIST>("Fog added up close too, where the PS2 has none, in the place's fog colour.",
                                     describe_fog_off_percent),
    fog_look_row<PORT_FOG_LOOK_PATCHINESS>("How uneven it is: thick and thin patches. Off is even.",
                                           describe_fog_off_percent),
    fog_look_row<PORT_FOG_LOOK_PATCH_SIZE>("How big the patches are, in the game's units. You stand about 220 tall.",
                                           nullptr),
    fog_look_row<PORT_FOG_LOOK_LOW_LYING>("How much thicker it is below eye level than above. Off is the same at "
                                          "every height.",
                                          describe_fog_off_percent),
    fog_look_row<PORT_FOG_LOOK_DRIFT>("How fast the patches move.", describe_fog_off_percent),
    {"Reset Fog Look", "Puts the fog's sliders back as they started.", RowKind::action, {}, {}, nullptr, nullptr,
     reset_fog_look, nullptr, fog_volumetric},
    {"Sky Fog Distance", "Moves the sky's fog out with the draw distance too; lightens dark skies.", RowKind::toggle,
     on_off, {}, get_sky_fog, set_sky_fog, nullptr, nullptr, distance_longer},
    {"Sky", "Modern: drawn behind everything, so far hills show.\nPS2: the dome at its real distance, hiding what is "
            "beyond it.",
     RowKind::choice, skies, {}, get_sky, set_sky, nullptr, nullptr, nullptr, nullptr, sky_overridden},
    {"Reflection Clipping", "Hides what is under the water from its reflection. Off: the PS2's.", RowKind::toggle,
     on_off, {}, get_reflection_clip, set_reflection_clip, nullptr, nullptr, nullptr, nullptr,
     reflection_clip_overridden},
    {"Arachnophobia", "Spiders are shown as a picture of a puppy, and make no sound.", RowKind::toggle,
     on_off, {}, get_arachnophobia, set_arachnophobia, nullptr, nullptr, nullptr, nullptr, arachnophobia_overridden},
    {"PS2 Video", "", RowKind::heading},
    {"Deinterlace", "Weaves the two 224-line fields into one picture. Off: each field alone, which breaks up text.",
     RowKind::toggle, on_off, {}, get_deinterlace, set_deinterlace, nullptr, nullptr, nullptr, nullptr,
     deinterlace_overridden},
    {"Progressive Scan", "Reads frame-mode pictures whole. Off: a field at a time, as the PS2.", RowKind::toggle,
     on_off, {}, get_progressive, set_progressive, nullptr, nullptr, nullptr, nullptr, progressive_overridden},
    {"Interlace Comb Removal",
     "Removes the comb that trails moving things while the view turns, and shows movies and menus whole.",
     RowKind::toggle, on_off, {}, get_whole_frame, set_whole_frame, nullptr, nullptr, nullptr, nullptr,
     whole_frame_overridden},
    {"Seamless Texture Scrolling", "Clouds, lava and water scroll without the PS2's seam.", RowKind::toggle, on_off,
     {}, get_seamless_scroll, set_seamless_scroll, nullptr, nullptr, nullptr, nullptr, seamless_scroll_overridden},
    {"Flicker Filter", "The PS2's blend of each row with the one above, made for a TV.", RowKind::toggle, on_off, {},
     get_flicker_filter, set_flicker_filter, nullptr, nullptr, nullptr, nullptr, flicker_filter_overridden},
};

// ---- Controls -------------------------------------------------------------------------------------------------------
// (port/include/port/controller_layouts.h's order)
const Choice controller_layouts[] = {{"Original", CONTROLLER_LAYOUT_ORIGINAL},
                                     {"Modern", CONTROLLER_LAYOUT_MODERN},
                                     {"Modern (Triggers)", CONTROLLER_LAYOUT_MODERN_TRIGGERS}};
static_assert(std::size(controller_layouts) == CONTROLLER_LAYOUT_COUNT);
int get_controller_layout() {
    return port_controls_layout();
}
// A modern layout leaves side steps and looking to the sticks: twin-stick comes on with it
void set_controller_layout(int layout) {
    port_controls_set_layout(layout);
    if (layout != CONTROLLER_LAYOUT_ORIGINAL) {
        port_twin_stick_set(1);
    }
    changed();
}

int get_trigger_press() {
    return port_controls_trigger_press();
}
void set_trigger_press(int percent) {
    port_controls_set_trigger_press(percent);
    changed();
}
void describe_trigger_press(int percent, char *out, size_t size) {
    std::snprintf(out, size, "%d%%", percent);
}

int get_twin_stick() {
    return port_twin_stick_setting() != 0;
}
void set_twin_stick(int on) {
    port_twin_stick_set(on);
    changed();
}

// (percent of the game's top speeds, as port_twin_stick_view_speed)
const Choice stick_turn_speeds[] = {{"0.5x", 50}, {"0.75x", 75}, {"1x (Original)", 100},
                                      {"1.5x", 150}, {"2x", 200}, {"2.5x", 250}, {"3x", 300}};
int get_stick_turn_speed() {
    return port_twin_stick_view_speed();
}
void set_stick_turn_speed(int percent) {
    port_twin_stick_set_view_speed(percent);
    changed();
}
bool twin_stick_on() {
    return port_twin_stick_setting() != 0;
}

int get_invert_stick_x() {
    return port_right_stick_invert_x();
}
void set_invert_stick_x(int on) {
    port_right_stick_set_invert_x(on);
    changed();
}
int get_invert_stick_y() {
    return port_right_stick_invert_y();
}
void set_invert_stick_y(int on) {
    port_right_stick_set_invert_y(on);
    changed();
}

int get_instant_wasd() {
    return port_walk_keys_instant_setting() != 0;
}
void set_instant_wasd(int on) {
    port_walk_keys_set_instant(on);
    changed();
}

int get_sensitivity() {
    return int(std::lround(port_controls_mouse_sensitivity() * 100.0));
}
void set_sensitivity(int percent) {
    port_controls_set_mouse(double(percent) / 100.0, port_controls_mouse_invert());
    changed();
}
void describe_sensitivity(int percent, char *out, size_t size) {
    std::snprintf(out, size, "%.2fx", double(percent) / 100.0);
}
int get_invert() {
    return port_controls_mouse_invert() != 0;
}
void set_invert(int on) {
    port_controls_set_mouse(port_controls_mouse_sensitivity(), on);
    changed();
}

int get_mouse_lead() {
    return port_controls_mouse_lead() != 0;
}
void set_mouse_lead(int on) {
    port_controls_set_mouse_lead(on);
    changed();
}

// What each mouse button presses outside play: one of the face buttons or none (an ACTION_, -1 none)
const Choice menu_presses[] = {{"Nothing", -1},          {"Cross", ACTION_CROSS},  {"Circle", ACTION_CIRCLE},
                               {"Square", ACTION_SQUARE}, {"Triangle", ACTION_TRIANGLE}, {"Start", ACTION_START},
                               {"Select", ACTION_SELECT}};
int get_menu_left() {
    return port_controls_menu_mouse(0);
}
void set_menu_left(int action) {
    port_controls_set_menu_mouse(0, action);
    changed();
}
int get_menu_right() {
    return port_controls_menu_mouse(1);
}
void set_menu_right(int action) {
    port_controls_set_menu_mouse(1, action);
    changed();
}
int get_menu_middle() {
    return port_controls_menu_mouse(2);
}
void set_menu_middle(int action) {
    port_controls_set_menu_mouse(2, action);
    changed();
}
int get_japanese_buttons() {
    return port_controls_japanese_buttons();
}
void set_japanese_buttons(int on) {
    port_controls_set_japanese_buttons(on);
    changed();
}

const char menu_mouse_help[] =
    "The button this click presses in the game's menus, the pause and conversations. In play, clicks follow Key "
    "bindings.";

// The Wii Remote's (port/include/port/wii_remote.h): shown while there is one
bool port_wii_remote_shown() {
    return port_wii_remote_connected() != 0;
}
const Choice wii_swings[] = {
    {"Off", WII_SWING_OFF}, {"Low", WII_SWING_LOW}, {"Normal", WII_SWING_NORMAL}, {"High", WII_SWING_HIGH}};
int get_wii_swing() {
    return port_wii_swing();
}
void set_wii_swing(int sensitivity) {
    port_wii_set_swing(sensitivity);
    changed();
}
int get_wii_calm_zone() {
    return port_wii_calm_zone();
}
void set_wii_calm_zone(int percent) {
    port_wii_set_calm_zone(percent);
    changed();
}
const Choice wii_bars[] = {{"Below the Screen", 0}, {"Above the Screen", 1}};
int get_wii_bar() {
    return port_wii_bar_above();
}
void set_wii_bar(int above) {
    port_wii_set_bar_above(above);
    changed();
}
int get_wii_speaker_volume() {
    return port_wii_speaker_volume();
}
void set_wii_speaker_volume(int percent) {
    port_wii_set_speaker_volume(percent);
    changed();
}

const SettingRow controls_rows[] = {
    {"Controller Layout",
     "The controller's buttons in play. Original: the PS2's, or your Key Bindings.\nModern: RB attacks, LB casts, X "
     "uses the shortcut.\nModern (Triggers): RT attacks, LT casts, RB acts (A too), LB uses the shortcut.\nMenus keep "
     "the original buttons. A modern layout turns on Twin-Stick Controls.",
     RowKind::choice, controller_layouts, {}, get_controller_layout, set_controller_layout},
    {"Japanese Buttons",
     "On a controller, Circle (B) confirms and acts, and Cross (A) goes back and opens the game's menu, as in Japan.",
     RowKind::toggle, on_off, {}, get_japanese_buttons, set_japanese_buttons},
    {"Twin-Stick Controls", "Left stick moves and strafes, right stick looks. Off uses the original layout.",
     RowKind::toggle, on_off, {}, get_twin_stick, set_twin_stick},
    {"Stick Turn Speed",
     "How fast the right stick turns and looks. Auto attack tracking speeds up enemies to match, so dodging stays as "
     "hard as the original.",
     RowKind::choice, stick_turn_speeds, {}, get_stick_turn_speed, set_stick_turn_speed, nullptr, nullptr, nullptr,
     twin_stick_on},
    {"Invert Right Stick X", "Pushing the right stick left turns right.", RowKind::toggle, on_off, {},
     get_invert_stick_x, set_invert_stick_x},
    {"Invert Right Stick Y", "Pushing the right stick up looks down.", RowKind::toggle, on_off, {},
     get_invert_stick_y, set_invert_stick_y},
    {"Instant WASD Acceleration",
     "W A S D walk at full speed at once. Off: they speed up and slow down as the game's own walking does.",
     RowKind::toggle, on_off, {}, get_instant_wasd, set_instant_wasd},
    {"Trigger Press Point", "How far LT and RT are pulled before they press. Lower presses sooner.", RowKind::number,
     {}, {PORT_TRIGGER_PRESS_MIN, PORT_TRIGGER_PRESS_MAX, 5}, get_trigger_press, set_trigger_press, nullptr,
     describe_trigger_press},
    {"Wii Remote", "", RowKind::heading, {}, {}, nullptr, nullptr, nullptr, nullptr, port_wii_remote_shown},
    {"Swing", "How hard to swing the Nunchuk or the Wii Remote for it to count as a button. Each is bound on Key "
     "Bindings.", RowKind::choice, wii_swings, {}, get_wii_swing, set_wii_swing, nullptr, nullptr,
     port_wii_remote_shown},
    {"Pointer Calm Zone", "How far from the middle of the screen the reticle moves before the view turns.",
     RowKind::number, {}, {WII_CALM_MIN, WII_CALM_MAX, 5}, get_wii_calm_zone, set_wii_calm_zone, nullptr,
     describe_trigger_press, port_wii_remote_shown},
    {"Sensor Bar", "Where the sensor bar is.", RowKind::choice, wii_bars, {}, get_wii_bar, set_wii_bar, nullptr, nullptr,
     port_wii_remote_shown},
    {"Speaker Volume",
     "The Wii Remote's speaker plays your weapon and the equipped spell, along with the main speakers. 0 turns it off.",
     RowKind::number, {}, {0, 100, 10}, get_wii_speaker_volume, set_wii_speaker_volume, nullptr, describe_trigger_press,
     port_wii_remote_shown},
    {"Mouse", "", RowKind::heading},
    {"Mouse Sensitivity", "", RowKind::number, {}, {25, 400, 5}, get_sensitivity, set_sensitivity, nullptr,
     describe_sensitivity},
    {"Invert Y Axis", "", RowKind::toggle, on_off, {}, get_invert, set_invert},
    {"Low-Latency Mouse Look",
     "Frames between the game's show the mouse's turn as soon as it is read. Off: the turn waits for the game's next "
     "frame.",
     RowKind::toggle, on_off, {}, get_mouse_lead, set_mouse_lead},
    {"Mouse in Menus", "", RowKind::heading},
    {"Left Click", menu_mouse_help, RowKind::choice, menu_presses, {}, get_menu_left, set_menu_left},
    {"Right Click", menu_mouse_help, RowKind::choice, menu_presses, {}, get_menu_right, set_menu_right},
    {"Middle Click", menu_mouse_help, RowKind::choice, menu_presses, {}, get_menu_middle, set_menu_middle},
};

// ---- Key bindings ---------------------------------------------------------------------------------------------------
void reset_bindings() {
    port_controls_reset();
    changed();
}

// (port/include/port/controller_presets.h's order)
const Choice controller_presets[] = {{"Default", CONTROLLER_PRESET_DEFAULT}, {"GameCube", CONTROLLER_PRESET_GAMECUBE},
                                     {"Wii Remote", CONTROLLER_PRESET_WII_REMOTE}};
static_assert(std::size(controller_presets) == CONTROLLER_PRESET_COUNT);
int get_controller_preset() {
    return port_controls_preset();
}
// A preset other than the PS2's is made for the original layout, with looking and side steps on the sticks
void set_controller_preset(int preset) {
    port_controls_apply_preset(preset);
    if (preset != CONTROLLER_PRESET_DEFAULT) {
        port_controls_set_layout(CONTROLLER_LAYOUT_ORIGINAL);
        port_twin_stick_set(1);
    }
    changed();
}
void describe_controller_preset(int preset, char *out, size_t size) {
    std::snprintf(out, size, "%s", preset < 0 ? port_own_text("Custom") : "");
}

const char binding_help[] =
    "Each action has two slots for keys or mouse buttons and two for controller buttons: a face button or a shoulder, "
    "a trigger, or an extra button such as a paddle when the system shows it.\nLeft and Right choose the slot; Enter "
    "(or a click on it) waits for the next key or button, which goes there. Delete (or a right click) empties the "
    "slot. F1 or five seconds stop the waiting.";

// The section's titles, before the action they come before (port/include/port/controls.h's order)
struct BindingGroup {
    int first_action;
    const char *title;
};
// The rows whose help is not the page's own
struct BindingHelp {
    int first_action, last_action;
    const char *help;
};
const BindingHelp binding_helps[] = {
    {ACTION_PLAYER_MENU, ACTION_PLAYER_MENU,
     "On a controller, L3 + R3 or Start + Select (Start + Z on a GameCube controller) always opens it too, and Home on a Wii Remote."},
    {ACTION_MENU_CONFIRM, ACTION_MENU_NEXT_PAGE,
     "In menus, this button does only this. Empty: menus use the same button as play."},
};
const char *help_of_binding(int action) {
    for (const BindingHelp &own : binding_helps) {
        if (action >= own.first_action && action <= own.last_action) {
            return own.help;
        }
    }
    return binding_help;
}

const BindingGroup binding_groups[] = {
    {ACTION_UP, "PS2 buttons"},   {ACTION_LEFT_STICK_UP, "Walking and looking"}, {ACTION_RUN, "Play"},
    {ACTION_QUICK_SAVE, "Saves"}, {ACTION_GS_CAPTURE, "Debugging"}, {ACTION_SHOW_FPS, "Display and mods"},
    {ACTION_MOD_FIRST, "Mods' keys"}, {ACTION_MENU_CONFIRM, "Menus"},
};

const auto binding_rows = [] {
    std::array<SettingRow, 2 + std::size(binding_groups) + ACTION_COUNT> rows = {};
    size_t at = 0;
    rows[at++] = {"Reset to defaults", "Every key and button back to its default, and the mouse settings too.",
                  RowKind::action,
                  {}, {}, nullptr, nullptr, reset_bindings};
    rows[at++] = {"Controller Preset",
                  "Fills the controller's slots below. GameCube and Wii Remote also turn on Twin-Stick Controls.",
                  RowKind::choice, controller_presets, {}, get_controller_preset, set_controller_preset, nullptr,
                  describe_controller_preset};
    size_t group = 0;
    for (int action = 0; action < ACTION_COUNT; action++) {
        if (group < std::size(binding_groups) && binding_groups[group].first_action == action) {
            rows[at++] = {binding_groups[group++].title, "", RowKind::heading};
        }
        SettingRow row = {port_controls_action_label(action), help_of_binding(action), RowKind::binding};
        row.action = action;
        rows[at++] = row;
    }
    return rows;
}();


// ---- Gameplay -------------------------------------------------------------------------------------------------------
const Choice door_speeds[] = {{"1x", 1}, {"2x", 2}, {"3x", 3}, {"4x", 4},
                              {"5x", 5}, {"6x", 6}, {"7x", 7}, {"8x", 8}};
int get_door_speed() {
    return port_options.door_speed;
}
void set_door_speed(int speed) {
    port_settings.door_speed = port_options.door_speed = speed;
    changed();
}
bool door_speed_overridden() {
    return port_options.door_speed != port_settings.door_speed;
}
const Choice game_speeds[] = {{"1x (Original)", 100}, {"1.25x", 125}, {"1.5x", 150}, {"1.75x", 175}, {"2x", 200}};
int get_game_speed() { // (the row's value in hundredths: the menu can only hold whole numbers)
    return (int)std::lround(port_options.game_speed * 100.0f);
}
void set_game_speed(int hundreds) {
    port_live_set(PORT_LIVE_GAME_SPEED, hundreds / 100.0); // (the live setter takes the speed itself)
}
bool game_speed_overridden() {
    return port_options.game_speed != port_settings.game_speed;
}

int get_necklace() {
    return port_options.myus_necklace != 0;
}
void set_necklace(int on) {
    port_settings.myus_necklace = port_options.myus_necklace = on;
    changed();
}
bool necklace_overridden() {
    return port_options.myus_necklace != port_settings.myus_necklace;
}
int get_jolt() { // on: the PS2's jolt (no_hit_jolt off)
    return port_options.no_hit_jolt == 0;
}
void set_jolt(int on) {
    port_settings.no_hit_jolt = port_options.no_hit_jolt = !on;
    changed();
}
bool jolt_overridden() {
    return port_options.no_hit_jolt != port_settings.no_hit_jolt;
}

int get_auto_loot_gold() {
    return port_options.auto_loot_gold != 0;
}
void set_auto_loot_gold(int on) {
    port_settings.auto_loot_gold = port_options.auto_loot_gold = on;
    changed();
}
bool auto_loot_gold_overridden() {
    return port_options.auto_loot_gold != port_settings.auto_loot_gold;
}
int get_easy_reach() {
    return port_options.easy_reach != 0;
}
void set_easy_reach(int on) {
    port_settings.easy_reach = port_options.easy_reach = on;
    changed();
}
bool easy_reach_overridden() {
    return port_options.easy_reach != port_settings.easy_reach;
}
int get_equipped_mark() {
    return port_options.equipped_mark != 0;
}
void set_equipped_mark(int on) {
    port_settings.equipped_mark = port_options.equipped_mark = on;
    changed();
}
int get_item_categories() {
    return port_options.item_categories != 0;
}
void set_item_categories(int on) {
    port_settings.item_categories = port_options.item_categories = on;
    changed();
}
int get_narrow_map_arrow() {
    return port_options.narrow_map_arrow != 0;
}
void set_narrow_map_arrow(int on) {
    port_settings.narrow_map_arrow = port_options.narrow_map_arrow = on;
    changed();
}
int get_detailed_notices() {
    return port_options.detailed_notices != 0;
}
void set_detailed_notices(int on) {
    port_settings.detailed_notices = port_options.detailed_notices = on;
    changed();
}
int get_instant_smith() {
    return port_options.instant_smith != 0;
}
void set_instant_smith(int on) {
    port_settings.instant_smith = port_options.instant_smith = on;
    changed();
}
int get_smith_jobs() {
    return port_options.smith_jobs != 0;
}
void set_smith_jobs(int on) {
    port_settings.smith_jobs = port_options.smith_jobs = on;
    changed();
}
// (in hundredths, as port_options.attack_tracking; Auto is PORT_ATTACK_TRACKING_AUTO)
const Choice attack_trackings[] = {{"Auto", PORT_ATTACK_TRACKING_AUTO}, {"1x (Original)", 100}, {"1.5x", 150},
                                   {"2x", 200}, {"3x", 300}, {"4x", 400}};
int get_attack_tracking() {
    return port_options.attack_tracking;
}
void set_attack_tracking(int hundredths) {
    port_settings.attack_tracking = port_options.attack_tracking = hundredths;
    changed();
}
void describe_attack_tracking(int hundredths, char *out, size_t size) {
    if (hundredths != PORT_ATTACK_TRACKING_AUTO) {
        out[0] = '\0'; // (the choice's label)
        return;
    }
    std::snprintf(out, size, port_own_text("Auto (%gx)"), double(port_attack_tracking_scale()));
}
// (percent, as port_options.sidestep_room)
const Choice sidestep_rooms[] = {{"100% (Original)", 100}, {"75%", 75}, {"50%", 50}, {"25%", 25}};
int get_sidestep_room() {
    return port_options.sidestep_room;
}
void set_sidestep_room(int percent) {
    port_settings.sidestep_room = port_options.sidestep_room = percent;
    changed();
}
int get_slash_defence() {
    return port_options.slash_defence != 0;
}
void set_slash_defence(int on) {
    port_settings.slash_defence = port_options.slash_defence = on;
    changed();
}

int get_stats() {
    return port_stats_options.on != 0;
}
void set_stats(int on) {
    port_stats_set_on(on);
    port_stats_options.menus = 1; // the menus' lines are what the mod is (extended_stats_menus stays in settings.json)
    changed();
}
bool stats_overridden() {
    return port_stats_options.forced != 0;
}
bool stats_on() {
    return port_stats_options.on != 0;
}
int get_durability() {
    return port_stats_options.durability != 0;
}
void set_durability(int on) {
    port_stats_options.durability = on;
    changed();
}
int get_timers() {
    return port_stats_options.timers != 0;
}
void set_timers(int on) {
    port_stats_options.timers = on;
    changed();
}
int get_damage() {
    return port_stats_options.damage != 0;
}
void set_damage(int on) {
    port_stats_options.damage = on;
    changed();
}
int get_bar() {
    return port_stats_options.bar != 0;
}
void set_bar(int on) {
    port_stats_options.bar = on;
    changed();
}
bool bar_on() {
    return port_stats_options.on != 0 && port_stats_options.bar != 0;
}
const Choice bar_places[] = {{"Top", PORT_STATS_BAR_TOP},
                             {"Top Left", PORT_STATS_BAR_TOP_LEFT},
                             {"Top Right", PORT_STATS_BAR_TOP_RIGHT},
                             {"Bottom", PORT_STATS_BAR_BOTTOM}};
static_assert(std::size(bar_places) == PORT_STATS_BAR_PLACE_COUNT);
int get_bar_place() {
    return int(port_stats_options.bar_place);
}
void set_bar_place(int place) {
    if (place >= 0 && place < PORT_STATS_BAR_PLACE_COUNT)
        port_stats_options.bar_place = PortStatsBarPlace(place);
    changed();
}
int get_stats_panel() {
    return port_stats_options.panel != 0;
}
void set_stats_panel(int on) {
    port_stats_options.panel = on;
    changed();
}


// ---- Map ------------------------------------------------------------------------------------------------------------
void map_changed() {
    port_automap_settings_changed();
}
int get_automap() {
    return port_automap.enabled != 0;
}
void set_automap(int on) {
    port_automap.enabled = on;
    map_changed();
}
bool automap_on() {
    return port_automap.enabled != 0;
}
bool minimap_on() {
    return port_automap.enabled && port_automap.minimap;
}
int get_minimap() {
    return port_automap.minimap != 0;
}
void set_minimap(int on) {
    port_automap.minimap = on;
    map_changed();
}
const Choice minimap_corners[] = {{"Top right", 0}, {"Bottom right", 1}, {"Top left", 2}, {"Bottom left", 3}};
int get_minimap_corner() {
    return port_automap.minimap_corner;
}
void set_minimap_corner(int corner) {
    port_automap.minimap_corner = corner;
    map_changed();
}
int get_minimap_size() {
    return port_automap.minimap_size;
}
void set_minimap_size(int percent) {
    port_automap.minimap_size = percent;
    map_changed();
}
void describe_minimap_size(int percent, char *out, size_t size) {
    std::snprintf(out, size, "%d%%", percent);
}
int get_minimap_reach() {
    return port_automap.minimap_zoom;
}
void set_minimap_reach(int hundreds) {
    port_automap.minimap_zoom = hundreds;
    map_changed();
}
void describe_minimap_reach(int hundreds, char *out, size_t size) {
    std::snprintf(out, size, "%d00", hundreds);
}
int get_minimap_opacity() {
    return port_automap.opacity;
}
void set_minimap_opacity(int percent) {
    port_automap.opacity = percent;
    map_changed();
}
int get_full_opacity() {
    return port_automap.full_opacity;
}
void set_full_opacity(int percent) {
    port_automap.full_opacity = percent;
    map_changed();
}
int get_reveal() {
    return port_automap.reveal != 0;
}
void set_reveal(int on) {
    port_automap.reveal = on;
    map_changed();
}
int get_map_items() {
    return port_automap.items != 0;
}
void set_map_items(int on) {
    port_automap.items = on;
    map_changed();
}
int get_map_enemies() {
    return port_automap.enemies != 0;
}
void set_map_enemies(int on) {
    port_automap.enemies = on;
    map_changed();
}
int get_map_secrets() {
    return port_automap.secrets != 0;
}
void set_map_secrets(int on) {
    port_automap.secrets = on;
    map_changed();
}
int get_map_hints() {
    return port_automap.hints != 0;
}
void set_map_hints(int on) {
    port_automap.hints = on;
    map_changed();
}


// ---- Hands ----------------------------------------------------------------------------------------------------------
int get_hands() {
    return port_hands.enabled != 0;
}
void set_hands(int on) {
    port_hands_set_enabled(on);
}
bool hands_overridden() {
    return port_hands.forced != 0;
}
bool hands_on() {
    return port_hands.enabled != 0;
}
int get_hands_fade() {
    return port_hands.fade != 0;
}
void set_hands_fade(int on) {
    port_hands_set_fade(on);
}
int get_hands_size() {
    return int(std::lround(port_hands.scale * 100.0f));
}
void set_hands_size(int percent) {
    port_hands_set_scale(float(percent) / 100.0f);
}
const Choice hands_corners[] = {{"Bottom Left", PORT_HANDS_BOTTOM_LEFT},
                                {"Bottom Right", PORT_HANDS_BOTTOM_RIGHT},
                                {"Top Right", PORT_HANDS_TOP_RIGHT},
                                {"Top Left", PORT_HANDS_TOP_LEFT}};
static_assert(std::size(hands_corners) == PORT_HANDS_CORNER_COUNT);
int get_hands_corner() {
    return int(port_hands.corner);
}
void set_hands_corner(int corner) {
    port_hands_set_corner(PortHandsCorner(corner));
}
const Choice hands_layouts[] = {{"Cross-Shaped", PORT_HANDS_LAYOUT_CROSS}, {"Row", PORT_HANDS_LAYOUT_ROW}};
static_assert(std::size(hands_layouts) == PORT_HANDS_LAYOUT_COUNT);
int get_hands_layout() {
    return int(port_hands.layout);
}
void set_hands_layout(int layout) {
    port_hands_set_layout(PortHandsLayout(layout));
}
const Choice hands_cards[] = {{"Tall", PORT_HANDS_CARDS_TALL}, {"Square-Shaped", PORT_HANDS_CARDS_SQUARE}};
static_assert(std::size(hands_cards) == PORT_HANDS_CARDS_COUNT);
int get_hands_cards() {
    return int(port_hands.cards);
}
void set_hands_cards(int cards) {
    port_hands_set_cards(PortHandsCards(cards));
}


// ---- The HUD's fade when idle (port/include/port/hud_fade.h) ----------------------------------------------------
const Choice hud_fades[] = {{"Off", PORT_HUD_FADE_OFF}, {"Dim", PORT_HUD_FADE_DIM}, {"Hide", PORT_HUD_FADE_HIDE}};
static_assert(std::size(hud_fades) == PORT_HUD_FADE_COUNT);
int get_hud_fade() {
    return int(port_hud_fade());
}
void set_hud_fade(int fade) {
    port_hud_fade_set(PortHudFade(fade));
}


// ---- Saves ----------------------------------------------------------------------------------------------------------
// (whole words, so that each is translated as it is shown)
const char *const quick_slot_names[] = {OWN_WORD("Slot 0"), OWN_WORD("Slot 1"), OWN_WORD("Slot 2"), OWN_WORD("Slot 3"),
                                        OWN_WORD("Slot 4"), OWN_WORD("Slot 5"), OWN_WORD("Slot 6"), OWN_WORD("Slot 7"),
                                        OWN_WORD("Slot 8"), OWN_WORD("Slot 9")};
static_assert(std::size(quick_slot_names) == PORT_QUICK_SLOTS);
const std::array<Choice, PORT_QUICK_SLOTS> quick_slots = [] {
    std::array<Choice, PORT_QUICK_SLOTS> choices = {};
    for (int slot = 0; slot < PORT_QUICK_SLOTS; slot++) {
        choices[size_t(slot)] = {quick_slot_names[slot], slot};
    }
    return choices;
}();
int get_quick_slot() {
    return port_settings.quick_slot;
}
void set_quick_slot(int slot) {
    port_settings.quick_slot = slot;
    changed();
}
void describe_quick_slot(int slot, char *out, size_t size) {
    PortQuickInfo info;
    if (port_quick_info(slot, &info)) {
        std::snprintf(out, size, port_own_text("Slot %d: level %d, HP %d/%d"), slot, info.level, info.hp, info.hp_max);
    } else {
        std::snprintf(out, size, port_own_text("Slot %d: empty"), slot);
    }
}
void quick_save() {
    port_quick_request_save(port_settings.quick_slot);
}
void quick_load() {
    port_quick_request_load(port_settings.quick_slot);
}
bool quick_slot_full() {
    PortQuickInfo info;
    return port_quick_info(port_settings.quick_slot, &info) != 0;
}

// The quick save history (port/include/port/quick_history.h): its saves newest first, chosen by their place
int history_choice = 0;
bool history_any() {
    return port_quick_history_count() > 0;
}
int history_top() {
    return port_quick_history_count() - 1;
}
int get_history_choice() {
    history_choice = std::min(history_choice, std::max(history_top(), 0));
    return history_choice;
}
void set_history_choice(int index) {
    history_choice = index;
}
// how long ago it was saved, in the computer's time: "Just now", "12 min ago", "2 h ago", "2 h 5 min ago", "1 day ago", "3 days ago"
void describe_history_choice(int index, char *out, size_t size) {
    PortQuickInfo info;
    if (!port_quick_history_info(index, &info)) {
        std::snprintf(out, size, "-");
        return;
    }
    const long long minutes = std::max(0LL, (long long)(std::time(nullptr) - info.time) / 60);
    if (minutes < 1) {
        std::snprintf(out, size, "%s", port_own_text("Just now"));
    } else if (minutes < 60) {
        std::snprintf(out, size, port_own_text("%lld min ago"), minutes);
    } else if (minutes < 24 * 60 && minutes % 60 == 0) {
        std::snprintf(out, size, port_own_text("%lld h ago"), minutes / 60);
    } else if (minutes < 24 * 60) {
        std::snprintf(out, size, port_own_text("%lld h %lld min ago"), minutes / 60, minutes % 60);
    } else if (minutes < 2 * 24 * 60) {
        std::snprintf(out, size, "%s", port_own_text("1 day ago"));
    } else {
        std::snprintf(out, size, port_own_text("%lld days ago"), minutes / (24 * 60));
    }
}
// where and how the chosen one was: the map's name, the level and HP, the play time
const char *history_choice_note() {
    static char text[256];
    PortQuickInfo info;
    if (!port_quick_history_info(get_history_choice(), &info)) {
        return "";
    }
    const char *name = port_own_text(port_teleport_map_name(info.map_tag & 0xFF));
    const unsigned played = info.play_seconds;
    std::snprintf(text, sizeof(text), port_own_text("Level %d, HP %d/%d. Played %u:%02u:%02u."), info.level, info.hp,
                  info.hp_max, played / 3600, played / 60 % 60, played % 60);
    if (name[0] != 0) {
        std::string named = std::string(name) + ". " + text; // (the map's name: the disc's, in its language)
        std::snprintf(text, sizeof(text), "%s", named.c_str());
    }
    if (info.before_coop) {
        const std::string marked = std::string(port_own_text("Before Co-op")) + ". " + text;
        std::snprintf(text, sizeof(text), "%s", marked.c_str());
    }
    return text;
}
void history_load() {
    port_quick_history_request_load(get_history_choice());
}


// ---- Sound and the menu ---------------------------------------------------------------------------------------------
int get_volume() {
    return port_settings.volume;
}
void set_volume(int volume) {
    port_settings.volume = volume;
    port_settings_apply_audio();
    changed();
}
int get_mute() {
    return port_settings.mute != 0;
}
void set_mute(int on) {
    port_settings.mute = on;
    port_settings_apply_audio();
    changed();
}
int get_pause() {
    return port_settings.pause_when_open != 0;
}
void set_pause(int on) {
    port_settings.pause_when_open = on;
    changed();
}
int get_bow_reticle() {
    return port_settings.bow_reticle != 0;
}
void set_bow_reticle(int on) {
    port_settings.bow_reticle = on;
    changed();
}
int get_discord() {
    return port_discord_on();
}
void set_discord(int on) {
    port_discord_set(on);
    changed();
}
bool discord_available() {
    return port_discord_available() != 0;
}
// ---- RetroAchievements: signed out, the name then the password typed into their rows; signed in, Sign Out in the
// password's place (as many rows either way: the cursor stays where it was)
constexpr const char *kAchievementsName = "ra_name", *kAchievementsPassword = "ra_password";
std::string &achievements_name() { // (typed, not signed in with yet)
    static std::string name;
    return name;
}
bool achievements_available() {
    return port_achievements_available() != 0;
}
bool achievements_signed_out() {
    return port_achievements_available() && port_achievements_user()[0] == 0;
}
bool achievements_signed_in() {
    return port_achievements_available() && port_achievements_user()[0] != 0;
}
bool achievements_name_given() {
    return !achievements_name().empty();
}
void type_achievements_password() {
    text_entry().begin(kAchievementsPassword, "", TextEntry::Look::hidden, 256, [](const std::string &password) {
        if (!password.empty()) {
            port_achievements_sign_in(achievements_name().c_str(), password.c_str());
        }
    });
}
void type_achievements_name() {
    text_entry().begin(kAchievementsName, achievements_name(), TextEntry::Look::plain, 64, [](const std::string &name) {
        achievements_name() = name;
    });
}
void describe_achievements_name(int, char *out, size_t size) {
    const std::string text = text_entry().typing(kAchievementsName) ? text_entry().shown()
                             : achievements_signed_in()                 ? port_achievements_user()
                                                                        : achievements_name();
    std::snprintf(out, size, "%s", text.c_str());
}
void describe_achievements_password(int, char *out, size_t size) {
    std::snprintf(out, size, "%s", text_entry().typing(kAchievementsPassword) ? text_entry().shown().c_str() : "");
}
void achievements_sign_out() {
    achievements_name() = port_achievements_user(); // (the name's row goes on showing it, the password's comes back)
    port_achievements_sign_out();
}
int get_skip_logos() {
    return port_settings.skip_logos != 0;
}
void set_skip_logos(int on) {
    port_settings.skip_logos = on;
    changed();
}
bool update_due() {
    return update_badge_due();
}
const char *update_summary() {
    return update_badge_summary();
}


// ---- Cheats ---------------------------------------------------------------------------------------------------------
int get_invincible() {
    return port_options.invincible != 0;
}
void set_invincible(int on) {
    port_options.invincible = on; // (never saved: one run's)
}
int get_spell_level() {
    return port_cheat_spell_level();
}
void set_spell_level(int level) {
    port_cheat_set_spell_level(level);
}
void give_spells() {
    port_cheat_request(PORT_CHEAT_SPELLS);
}
void give_equipment() {
    port_cheat_request(PORT_CHEAT_EQUIPMENT);
}
void give_items() {
    port_cheat_request(PORT_CHEAT_ITEMS);
}
void give_magic() {
    port_cheat_request(PORT_CHEAT_MAGIC);
}
void give_all() {
    port_cheat_request(PORT_CHEAT_SPELLS | PORT_CHEAT_EQUIPMENT | PORT_CHEAT_ITEMS | PORT_CHEAT_MAGIC);
}
const char *cheat_message() {
    return port_cheat_message();
}
int get_enemies_ignore() {
    return port_enemies_ignore();
}
void set_enemies_ignore(int on) {
    port_enemies_ignore_set(on); // (never saved: one run's)
}
int get_cinematic() {
    return port_cinematic_enabled();
}
void set_cinematic(int on) {
    port_cinematic_set_enabled(on); // (never saved: one run's)
}
bool cinematic_on() {
    return port_cinematic_enabled() != 0;
}
int get_cinematic_speed() {
    return port_cinematic_speed();
}
void set_cinematic_speed(int units_per_s) {
    port_cinematic_set_speed(units_per_s);
}
// the smoothing rows count hundredths of a second
int get_move_smoothing() {
    return int(std::lround(port_cinematic_move_smoothing_s() * 100.0f));
}
void set_move_smoothing(int hundredths) {
    port_cinematic_set_move_smoothing_s(float(hundredths) / 100.0f);
}
int get_look_smoothing() {
    return int(std::lround(port_cinematic_look_smoothing_s() * 100.0f));
}
void set_look_smoothing(int hundredths) {
    port_cinematic_set_look_smoothing_s(float(hundredths) / 100.0f);
}
void describe_hundredths_s(int hundredths, char *out, size_t size) {
    std::snprintf(out, size, "%.2f s", double(hundredths) / 100.0);
}
const char cheat_help[] = "Applied once you are in play (not in a menu or message). A save made after keeps it.";

// Teleport (port/include/port/teleport.h): a map of the disc's and a place in it, read from the map's file
struct TeleportChoice {
    int map_index = -1; // in the disc's maps; -1: not chosen yet (the player's map, when first asked)
    int place = 0;
    int places_for = -1; // the map `places` holds
    int place_count = 0;
    PortTeleportPlace places[PORT_TELEPORT_PLACES] = {};
};
TeleportChoice teleport;

bool teleport_maps_found() {
    return port_teleport_map_count() > 0;
}
int teleport_map_top() {
    return port_teleport_map_count() - 1;
}
int get_teleport_map() {
    const int count = port_teleport_map_count();
    if (teleport.map_index >= 0 && teleport.map_index < count) {
        return teleport.map_index;
    }
    PortGameReadout game;
    kf4_game_readout(&game);
    teleport.map_index = 0;
    for (int i = 0; i < count; i++) {
        if (port_teleport_map(i) == (game.map_tag & 0xFF)) {
            teleport.map_index = i;
        }
    }
    return teleport.map_index;
}
void set_teleport_map(int index) {
    teleport.map_index = index;
    teleport.place = 0;
}
// the map's number on the row (its name is too long beside the bar) and its name under the help
void describe_teleport_map(int index, char *out, size_t size) {
    std::snprintf(out, size, "%03d", port_teleport_map(index));
}
const char *teleport_map_name() {
    return port_teleport_map_name(port_teleport_map(get_teleport_map()));
}
// the chosen map's places, read from the disc when the map changes
int teleport_place_count() {
    const int map = port_teleport_map(get_teleport_map());
    if (teleport.places_for != map) {
        teleport.place_count = port_teleport_places(map, teleport.places);
        teleport.places_for = map;
    }
    return teleport.place_count;
}
bool teleport_places_found() {
    return teleport_place_count() > 0;
}
int teleport_place_top() {
    return teleport_place_count() - 1;
}
int get_teleport_place() {
    if (teleport.place >= teleport_place_count()) {
        teleport.place = 0;
    }
    return teleport.place;
}
void set_teleport_place(int place) {
    teleport.place = place;
}
void describe_teleport_place(int place, char *out, size_t size) {
    std::snprintf(out, size, "%s", place < teleport_place_count() ? teleport.places[place].label : "");
}
void teleport_go() {
    port_teleport_request(port_teleport_map(get_teleport_map()), get_teleport_place());
}
const char *teleport_message() {
    return port_quick_message();
}


// ---- The tabs' rows (after every get / set above) ------------------------------------------------------------------
const SettingRow gameplay_rows[] = {
    {"Door Speed", "Speed of doors and wall panels. 1x is the original.", RowKind::choice, door_speeds,
     {}, get_door_speed, set_door_speed, nullptr, nullptr, nullptr, nullptr, door_speed_overridden},
    {"Game Speed",
     "The gameplay runs this many times faster. Music, sound, menus, and cinematics are unaffected.",
     RowKind::choice, game_speeds, {}, get_game_speed, set_game_speed, nullptr, nullptr, nullptr, nullptr,
     game_speed_overridden},
    {"Camera Jolt on Hit", "Heavy hits jolt the camera down. Flash, rumble and knockback still apply when off.",
     RowKind::toggle, on_off, {}, get_jolt, set_jolt, nullptr, nullptr, nullptr, nullptr, jolt_overridden},
    {"Auto-Loot Gold", "Picks up gold from defeated enemies automatically.", RowKind::toggle, on_off, {},
     get_auto_loot_gold, set_auto_loot_gold, nullptr, nullptr, nullptr, nullptr, auto_loot_gold_overridden},
    {"Easier Interaction", "Pick up items and use keys without aiming right at the spot.", RowKind::toggle, on_off, {},
     get_easy_reach, set_easy_reach, nullptr, nullptr, nullptr, nullptr, easy_reach_overridden},
    {"Detailed Notices", "Notices say what changed: the magic learned, the level reached, the weapon and magic levels, "
     "the new Physical and Magic Power.", RowKind::toggle, on_off, {}, get_detailed_notices, set_detailed_notices},
    {"Instant Smith", "Smith repairs and upgrades finish instantly. Also shows the stat changes.",
     RowKind::toggle, on_off, {}, get_instant_smith, set_instant_smith},
    {"Smith Job Timers", "Receive at the smith lists every item he holds. Items not ready are greyed, with the time "
     "left.", RowKind::toggle, on_off, {}, get_smith_jobs, set_smith_jobs},
    {"Difficulty", "", RowKind::heading},
    {"Attack Tracking",
     "How fast enemies turn to track you while winding up an attack. Auto uses 3x with a mouse and, with a "
     "controller, the Stick Turn Speed.",
     RowKind::choice, attack_trackings, {}, get_attack_tracking, set_attack_tracking, nullptr,
     describe_attack_tracking},
    {"Sidestep Room",
     "How much room an enemy's attack leaves you to step out of it, against the original game. Less room: enemies "
     "turn faster to follow you while they wind up, each attack by as much as it needs.",
     RowKind::choice, sidestep_rooms, {}, get_sidestep_room, set_sidestep_room},
    {"Slash Defence Fix", "Slash damage is reduced by Slash defence. Off: by Hit defence, as on the PS2.",
     RowKind::toggle, on_off, {}, get_slash_defence, set_slash_defence},
    {"Quick Slots", "", RowKind::heading},
    {"Quick Slots",
     "Two weapon slots, two spell slots and five item hotkeys, swapped with the D-pad. Select uses the item; Cross "
     "on an item in the Equipment screen assigns it.",
     RowKind::toggle, on_off, {}, get_hands, set_hands, nullptr, nullptr, nullptr, nullptr, hands_overridden},
    {"Fade When Idle", "Fades to a quarter after a few seconds without a hand key.", RowKind::toggle, on_off, {},
     get_hands_fade, set_hands_fade, nullptr, nullptr, nullptr, hands_on},
    {"HUD Size", "", RowKind::number, {},
     {int(PORT_HANDS_SCALE_MIN * 100.0f + 0.5f), int(PORT_HANDS_SCALE_MAX * 100.0f + 0.5f), 5}, get_hands_size,
     set_hands_size, nullptr, describe_percent, nullptr, hands_on},
    {"HUD Position", "Top Left places the slots below the health and magic bars.", RowKind::choice, hands_corners, {},
     get_hands_corner, set_hands_corner, nullptr, nullptr, nullptr, hands_on},
    {"HUD Layout", "Cross-Shaped: item slot set lower.\nRow: all three in a line.", RowKind::choice, hands_layouts,
     {}, get_hands_layout, set_hands_layout, nullptr, nullptr, nullptr, hands_on},
    {"Card Shape", "", RowKind::choice, hands_cards, {}, get_hands_cards, set_hands_cards, nullptr, nullptr, nullptr,
     hands_on},
};

const SettingRow interface_rows[] = {
    {"Menus", "", RowKind::heading},
    {"Item Categories", "The menu's Item screen lists categories first (Consumables, Maps, and so on), then the "
     "chosen category's items.", RowKind::toggle, on_off, {}, get_item_categories, set_item_categories},
    {"Mark Equipped Items", "Shops and the blacksmith show (E) after the items you have equipped.", RowKind::toggle,
     on_off, {}, get_equipped_mark, set_equipped_mark},
    {"Narrow Map Arrow", "Make the arrow on maps opened from Items narrower so your facing direction is easier to see.",
     RowKind::toggle, on_off, {}, get_narrow_map_arrow, set_narrow_map_arrow},
    {"HUD", "", RowKind::heading},
    {"Fade When Idle",
     "The health and magic bars, quick slots, minimap and ailment timers fade after a few seconds without attacking, "
     "casting or using an item, and come back when you do, or when you are hurt or healed.\nDim: to a quarter. "
     "Hide: completely.",
     RowKind::choice, hud_fades, {}, get_hud_fade, set_hud_fade},
    {"Bow Reticle", "While you draw a bow, marks where the arrow will land. It brightens when the bow is drawn far enough to shoot.",
     RowKind::toggle, on_off, {}, get_bow_reticle, set_bow_reticle},
    {"Map", "", RowKind::heading},
    {"Automap",
     "A map of where you have been, kept with each save. Opened by its key (M unless changed); the game waits while "
     "it is open.",
     RowKind::toggle, on_off, {}, get_automap, set_automap},
    {"Minimap", "", RowKind::toggle, on_off, {}, get_minimap, set_minimap, nullptr, nullptr, nullptr, automap_on},
    {"Minimap Position", "", RowKind::choice, minimap_corners, {}, get_minimap_corner, set_minimap_corner, nullptr,
     nullptr, nullptr, minimap_on},
    {"Minimap Size", "Percent of the picture.", RowKind::number, {}, {10, 45, 1}, get_minimap_size, set_minimap_size,
     nullptr, describe_minimap_size, nullptr, minimap_on},
    {"Minimap Range", "How far from you the minimap shows, in game units.", RowKind::number, {}, {20, 120, 5},
     get_minimap_reach, set_minimap_reach, nullptr, describe_minimap_reach, nullptr, minimap_on},
    {"Minimap Opacity", "", RowKind::number, {}, {20, 100, 5}, get_minimap_opacity, set_minimap_opacity, nullptr,
     describe_percent, nullptr, minimap_on},
    {"Full Map Opacity", "How much the full map's background hides the game.", RowKind::number, {}, {40, 100, 5},
     get_full_opacity, set_full_opacity, nullptr, describe_percent, nullptr, automap_on},
    {"Extended Stats", "", RowKind::heading},
    {"Extended Stats",
     "Hidden numbers in the game's menus: experience to the next level, hits and spells to the next Physical and "
     "Magical point, durability, hidden effects of equipment, what an item does.",
     RowKind::toggle, on_off, {}, get_stats, set_stats, nullptr, nullptr, nullptr, nullptr, stats_overridden},
    {"Equipment Durability", "Each piece's condition in percent; hits wear it down, the smith mends it.",
     RowKind::toggle, on_off, {}, get_durability, set_durability, nullptr, nullptr, nullptr, stats_on},
    {"Ailment Timers", "Running ailments and timed spell and item effects, with seconds left, beside the minimap.",
     RowKind::toggle, on_off, {}, get_timers, set_timers, nullptr, nullptr, nullptr, stats_on},
    {"Hit Log", "Each hit's real damage and the HP left (bottom left).", RowKind::toggle, on_off, {}, get_damage,
     set_damage, nullptr, nullptr, nullptr, stats_on},
    {"Enemy Health Bar", "The health of the last enemy you hit, for a few seconds after each hit.", RowKind::toggle,
     on_off, {}, get_bar, set_bar, nullptr, nullptr, nullptr, stats_on},
    {"Enemy Health Position", "Top Left places the bar below the health and magic bars.", RowKind::choice,
     bar_places, {}, get_bar_place, set_bar_place, nullptr, nullptr, nullptr, bar_on},
    {"Stats Panel", "Everything in one panel, on its key (F6 unless changed).", RowKind::toggle, on_off, {},
     get_stats_panel, set_stats_panel, nullptr, nullptr, nullptr, stats_on},
};

// ---- Language: General's Language row and Add Disc... (disc_choice.hpp) --------------------------------------------------
bool language_overridden() {
    return port_options.language_forced != 0;
}

const SettingRow general_rows[] = {
    // (on every disc: every release's languages, those of discs not added dimmed, so that a player learns another disc
    // plays in another language)
    {"Language", "", RowKind::heading},
    {"Language",
     "The disc's text, menus and movies in this language.\nDimmed: on a disc not added (Add Disc...). The European "
     "release has English, French, German, Italian and Spanish; the Japanese release, Japanese.",
     RowKind::choice, language_choices(), {}, language_chosen, language_choose, nullptr, nullptr, nullptr, nullptr,
     language_overridden, language_note, -1, nullptr, language_flag, language_available},
    {"Opening Voice",
     "The narrator of the opening movie. With a voice in another language than the game's, the opening has "
     "subtitles.\nDimmed: on a disc not added (Add Disc...). The Japanese release has the Japanese voice, the others "
     "the English one.",
     RowKind::choice, opening_voice_choices(), {}, opening_voice_chosen, opening_voice_choose, nullptr, nullptr, nullptr,
     nullptr, nullptr, nullptr, -1, nullptr, nullptr, opening_voice_available},
    {"Add Disc...",
     "Another King's Field IV disc to play: an image (.iso, .chd) or a copied disc's folder. Its languages join the "
     "list above. The disc is not copied: keep it where it is.",
     RowKind::action, {}, {}, nullptr, nullptr, add_disc, nullptr, nullptr, nullptr, nullptr, add_disc_note},
    {"Restart Now", "Starts Holyland again in the new language. Play since your last save is lost.", RowKind::action,
     {}, {}, nullptr, nullptr, language_restart, nullptr, language_waits},
    {"Update Available", "", RowKind::heading, {}, {}, nullptr, nullptr, nullptr, nullptr, update_due},
    {"Update Now", "Closes the game; the launcher downloads and installs the new release and starts again.",
     RowKind::action, {}, {}, nullptr, nullptr, update_badge_update_now, nullptr, update_due, nullptr, nullptr,
     update_summary},
    {"Open Download Page", "Opens the release's page in your browser; install it over this one.", RowKind::action,
     {}, {}, nullptr, nullptr, update_badge_open_page, nullptr, update_due, nullptr, nullptr, update_summary},
    {"Skip This Version", "No more notices until the next version.", RowKind::action, {}, {}, nullptr, nullptr,
     update_badge_skip, nullptr, update_due, nullptr, nullptr, update_summary},
    {"Audio", "", RowKind::heading},
    {"Volume", "", RowKind::number, {}, {0, 100, 5}, get_volume, set_volume, nullptr, describe_percent},
    {"Mute", "", RowKind::toggle, on_off, {}, get_mute, set_mute},
    {"Quick Save", "", RowKind::heading},
    {"Quick Save Slot",
     "The slot F2 and F4 use (unless changed). Quick saves are the game's own save, taken where you stand, and load in "
     "any version. The save points' saves are separate.",
     RowKind::choice, quick_slots, {}, get_quick_slot, set_quick_slot, nullptr, describe_quick_slot},
    {"Quick Save", "Saves when the menu closes (in play, not in menus, messages or events).", RowKind::action, {}, {},
     nullptr, nullptr, quick_save},
    {"Quick Load", "Loads when the menu closes. Enemies come back as when entering a map.", RowKind::action, {}, {},
     nullptr, nullptr, quick_load, nullptr, nullptr, quick_slot_full},
    {"Earlier Save",
     "Every quick save is also kept here, in case one was taken at a bad moment. The newest few stay, then one for "
     "every ten minutes of play and the last one on each map before you left it.",
     RowKind::number, {}, {0, 0, 1}, get_history_choice, set_history_choice, nullptr, describe_history_choice,
     history_any, nullptr, nullptr, history_choice_note, -1, history_top},
    {"Load Earlier Save", "Loads when the menu closes. Enemies come back as when entering a map.", RowKind::action, {},
     {}, nullptr, nullptr, history_load, nullptr, history_any, nullptr, nullptr, history_choice_note},
    {"Title Screen", "", RowKind::heading},
    {"Skip Logos", "Starts at the title's menu, past the logos and PUSH START BUTTON.", RowKind::toggle, on_off, {},
     get_skip_logos, set_skip_logos},
    {"Discord", "", RowKind::heading, {}, {}, nullptr, nullptr, nullptr, nullptr, discord_available},
    {"Discord Presence",
     "While Discord is running, your profile shows the map you are on, your level, HP, MP and the time played. Friends can ask to join a room you host.",
     RowKind::toggle, on_off, {}, get_discord, set_discord, nullptr, nullptr, discord_available},
    {"RetroAchievements", "", RowKind::heading, {}, {}, nullptr, nullptr, nullptr, nullptr,
     achievements_available},
    {"User Name", "Your name on retroachievements.org, to earn its achievements for King's Field IV (Casual mode).",
     RowKind::action, {}, {}, nullptr, nullptr, type_achievements_name, describe_achievements_name,
     achievements_available, achievements_signed_out, nullptr, port_achievements_status},
    {"Password", "Enter signs in. The password is not kept.", RowKind::action, {}, {}, nullptr, nullptr,
     type_achievements_password, describe_achievements_password, achievements_signed_out, achievements_name_given,
     nullptr, port_achievements_status},
    {"Sign Out", "", RowKind::action, {}, {}, nullptr, nullptr, achievements_sign_out,
     nullptr, achievements_signed_in, nullptr, nullptr, port_achievements_status},
    {"Menu", "", RowKind::heading},
    {"Pause While Open", "The game holds still while this menu is open.", RowKind::toggle, on_off, {}, get_pause,
     set_pause},
};

const SettingRow report_rows[] = {
    {"Make a Report",
     "Saves a report file (.zip) and opens GitHub's issue form in your browser. Drag the file into the form.\n"
     "It holds the game's log, your PC's details, your settings, a picture of the game, its last seconds of sound "
     "and your saves, with your user and computer names taken out. The game sends nothing itself.",
     RowKind::action, {}, {}, nullptr, nullptr, port_report_start, nullptr, nullptr, nullptr, nullptr,
     port_report_message},
};

// The same way out as closing the window (port/sdk/libpad.c): the settings and the mods' data are saved, the game is not
void quit_to_desktop() {
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    if (!SDL_PushEvent(&quit)) {
        std::fprintf(stderr, "[ui] quit to desktop: %s\n", SDL_GetError());
    }
}

// (a section of its own, the last: easy to find, and never a press away from a setting)
const SettingRow quit_rows[] = {
    {"Quit to Desktop", "Closes Holyland. Play since your last save is lost.", RowKind::action, {}, {}, nullptr, nullptr,
     quit_to_desktop},
};

const SettingRow cheats_rows[] = {
    {"Cheats", "", RowKind::heading},
    {"Invincible", "No HP lost. Off again at the next start.", RowKind::toggle, on_off, {}, get_invincible,
     set_invincible},
    {"Enemies Ignore You", "Enemies never notice you, and one you hit goes back to what it was doing. Off again at "
     "the next start.",
     RowKind::toggle, on_off, {}, get_enemies_ignore, set_enemies_ignore},
    {"Myu's Necklace Always On", "Its effect without wearing it, so the amulet slot is free.", RowKind::toggle, on_off,
     {}, get_necklace, set_necklace, nullptr, nullptr, nullptr, nullptr, necklace_overridden},
    {"Cinematic Camera", "", RowKind::heading},
    {"Cinematic Camera",
     "For filming. V or the controller's mute button flies the camera through walls and back down (unless changed "
     "in Key Bindings): it goes where you look, X and Left Ctrl rise and sink, Run is faster. The speed and the turn "
     "ease in and out, nothing can hurt you while flying, and no notice shows. Off again at the next start.",
     RowKind::toggle, on_off, {}, get_cinematic, set_cinematic},
    {"Flight Speed", "Units a second; Run flies four times as fast.", RowKind::number, {},
     {PORT_CINEMATIC_SPEED_MIN, PORT_CINEMATIC_SPEED_MAX, 100}, get_cinematic_speed, set_cinematic_speed, nullptr,
     nullptr, nullptr, cinematic_on},
    {"Move Smoothing", "How long the flight takes to reach the speed asked for, and to coast down again.",
     RowKind::number, {}, {5, 200, 5}, get_move_smoothing, set_move_smoothing, nullptr, describe_hundredths_s,
     nullptr, cinematic_on},
    {"Look Smoothing", "How far the view trails the mouse or the stick. It arrives late, never short.",
     RowKind::number, {}, {5, 200, 5}, get_look_smoothing, set_look_smoothing, nullptr, describe_hundredths_s,
     nullptr, cinematic_on},
    {"Map", "", RowKind::heading},
    {"Reveal Map", "Every floor, explored or not. Needs the automap.", RowKind::toggle, on_off, {}, get_reveal,
     set_reveal, nullptr, nullptr, nullptr, automap_on},
    {"Show Items", "Items on the ground and in containers, and enemy drops, through the fog.", RowKind::toggle,
     on_off, {}, get_map_items, set_map_items, nullptr, nullptr, nullptr, automap_on},
    {"Show Enemies", "Live enemies with their names and HP, through the fog.", RowKind::toggle, on_off, {},
     get_map_enemies, set_map_enemies, nullptr, nullptr, nullptr, automap_on},
    {"Show Traps and Secrets", "Traps and hidden or vanishing walls, through the fog.", RowKind::toggle, on_off, {},
     get_map_secrets, set_map_secrets, nullptr, nullptr, nullptr, automap_on},
    {"Show Lock Hints", "What each lock needs and whether you have it, and notes for puzzles (a blue ?).",
     RowKind::toggle, on_off, {}, get_map_hints, set_map_hints, nullptr, nullptr, nullptr, automap_on},
    {"Teleport", "", RowKind::heading, {}, {}, nullptr, nullptr, nullptr, nullptr, teleport_maps_found},
    {.label = "Map",
     .help = "Any map on the disc.",
     .kind = RowKind::number,
     .range = {0, 0, 1},
     .get = get_teleport_map,
     .set = set_teleport_map,
     .describe = describe_teleport_map,
     .shown = teleport_maps_found,
     .note = teleport_map_name,
     .range_max = teleport_map_top},
    {.label = "Place",
     .help = "Start: where the map puts you when you arrive without a door or stairs.\nItem: where one of the map's "
             "items lies.\nFloor: the middle of a large floor.",
     .kind = RowKind::number,
     .range = {0, 0, 1},
     .get = get_teleport_place,
     .set = set_teleport_place,
     .describe = describe_teleport_place,
     .shown = teleport_maps_found,
     .enabled = teleport_places_found,
     .range_max = teleport_place_top},
    {.label = "Teleport",
     .help = "Takes you there when the menu closes, with your items, stats and progress. A map you could not reach "
             "yet may not behave as in a real playthrough.",
     .kind = RowKind::action,
     .act = teleport_go,
     .shown = teleport_maps_found,
     .enabled = teleport_places_found,
     .note = teleport_message},
    {"Give", "", RowKind::heading},
    {"Spell Level", "The level spells are given at (1 to 3). Known spells change to it too.", RowKind::number, {},
     {1, 3, 1}, get_spell_level, set_spell_level},
    {"Give All Spells", cheat_help, RowKind::action, {}, {}, nullptr, nullptr, give_spells, nullptr, nullptr, nullptr,
     nullptr, cheat_message},
    {"Give All Weapons and Armour", cheat_help, RowKind::action, {}, {}, nullptr, nullptr, give_equipment, nullptr,
     nullptr, nullptr, nullptr, cheat_message},
    {"Give All Items (99 Each)", cheat_help, RowKind::action, {}, {}, nullptr, nullptr, give_items, nullptr, nullptr,
     nullptr, nullptr, cheat_message},
    {"Max Magic", cheat_help, RowKind::action, {}, {}, nullptr, nullptr, give_magic, nullptr, nullptr, nullptr, nullptr,
     cheat_message},
    {"Give Everything", cheat_help, RowKind::action, {}, {}, nullptr, nullptr, give_all, nullptr, nullptr, nullptr,
     nullptr, cheat_message},
};

} // namespace
extern std::array<SettingRow, 160> mod_rows_table; // the Mods page (port/ui/mods_rows.cpp)
namespace {

bool cheats_shown() {
    return port_settings.cheats_shown != 0; // (the logo's five clicks: port/ui/player_ui.cpp)
}

// ---- Co-op (port/include/port/coop.h) ---------------------------------------------------------------------------------
constexpr const char *kCoopName = "coop_name";
constexpr const char *kCoopCode = "coop_code";
constexpr const char *kCoopJoinHelp = "You share the host's items and level. Your current game is saved first.";
constexpr std::size_t kCoopNameMost = 16;

bool coop_outside() { return port_coop_state() == PORT_COOP_OFF; }
bool coop_inside() { return !coop_outside(); }
bool coop_shown() { return port_coop_available() != 0; }

void type_coop_name() {
    text_entry().begin(kCoopName, port_settings.coop_name, TextEntry::Look::plain, kCoopNameMost, [](const std::string &name) {
        std::snprintf(port_settings.coop_name, sizeof(port_settings.coop_name), "%s", name.c_str());
        port_settings_changed();
    }, name_letters);
}
void describe_coop_name(int, char *out, size_t size) {
    const std::string text = text_entry().typing(kCoopName) ? text_entry().shown()
                             : port_settings.coop_name[0] != 0 ? port_settings.coop_name : port_own_text(OWN_WORD("Player"));
    std::snprintf(out, size, "%s", text.c_str());
}
// The code a friend sent, if it is what was copied last
std::string copied_code() {
    char *copied = SDL_GetClipboardText();
    const std::string code = copied != nullptr ? copied : "";
    SDL_free(copied);
    return port_coop_code_valid(code.c_str()) && !port_coop_code_own(code.c_str()) ? code : "";
}
void host_coop_room() {
    port_coop_ask_host();
    port_player_ui_close(); // (the game opens the room, and is held still under the menu)
}
void type_coop_code() {
    text_entry().begin(kCoopCode, copied_code(), TextEntry::Look::plain, 16, [](const std::string &code) {
        if (port_coop_code_valid(code.c_str())) {
            port_coop_ask_join(code.c_str());
            port_player_ui_close();
        } else if (!code.empty()) {
            port_player_ui_notice(port_own_text(OWN_WORD("That is not a room's code: they are 8 letters and digits.")), 5000);
        }
    }, code_letters);
}
void describe_coop_code(int, char *out, size_t size) {
    std::snprintf(out, size, "%s", text_entry().typing(kCoopCode) ? text_entry().shown().c_str() : "");
}
void describe_coop_room(int, char *out, size_t size) {
    const std::string code = port_coop_code();
    if (code.size() == 8)
        std::snprintf(out, size, "%s-%s", code.substr(0, 4).c_str(), code.substr(4).c_str());
    else
        std::snprintf(out, size, "%s", code.c_str());
}
void copy_coop_code() {
    if (SDL_SetClipboardText(port_coop_code())) {
        port_player_ui_notice(port_own_text(OWN_WORD("The code is copied.")), 3000);
    }
}
// Who asks to join on Discord, one at a time (port/include/port/discord_presence.h)
bool coop_asker_there() {
    char name[64];
    return port_discord_asker(name, sizeof(name)) != 0;
}
void describe_coop_asker(int, char *out, size_t size) {
    if (!port_discord_asker(out, size))
        out[0] = 0;
}
template <int n> bool coop_player_there() {
    char name[64];
    return port_coop_hosting() && port_coop_player_name(n, name, sizeof(name));
}
template <int n> void describe_coop_player(int, char *out, size_t size) {
    if (!port_coop_player_name(n, out, size))
        out[0] = 0;
}
template <int n> void send_coop_player_away() { port_coop_ask_send_away(n); }
template <int n> constexpr SettingRow coop_player_row() {
    return {"Remove Player", "Removes this player. They can't rejoin this room.", RowKind::action, {}, {}, nullptr, nullptr,
            send_coop_player_away<n>, describe_coop_player<n>, coop_player_there<n>};
}


// The rules: a guest sees the room's, and only the host changes them
bool coop_rules_own() { return !coop_inside() || port_coop_hosting() != 0; }
const char *coop_rules_note() { return coop_rules_own() ? "" : port_own_text(OWN_WORD("Set by the host")); }
PortCoopRules coop_rules_now() {
    PortCoopRules rules;
    port_coop_rules(&rules);
    return rules;
}
template <int PortSettings::*field> void set_coop_setting(int value) {
    port_settings.*field = value;
    port_settings_changed();
}
int get_coop_party() { return port_settings.coop_party != 0; }
int get_enemy_health() { return coop_rules_now().enemy_health; }
int get_longest_wait() { return coop_rules_now().longest_wait; }
int get_enemy_damage() { return coop_rules_now().enemy_damage; }
int get_go_to_friend() { return coop_rules_now().go_to_friend; }
const Choice enemy_healths[] = {{"Normal", PORT_COOP_HEALTH_NORMAL}, {"+25%", PORT_COOP_HEALTH_25}, {"+50%", PORT_COOP_HEALTH_50}, {"+100%", PORT_COOP_HEALTH_100}};
const Choice enemy_damages[] = {{"Normal", PORT_COOP_DAMAGE_NORMAL}, {"+10%", PORT_COOP_DAMAGE_10}, {"+25%", PORT_COOP_DAMAGE_25}, {"+50%", PORT_COOP_DAMAGE_50}};
const Choice longest_waits[] = {{"10 seconds", PORT_COOP_WAIT_10}, {"30 seconds", PORT_COOP_WAIT_30}, {"60 seconds", PORT_COOP_WAIT_60}};

template <int n> bool coop_friend_there() {
    char name[64];
    return port_coop_state() == PORT_COOP_IN_ROOM && coop_rules_now().go_to_friend && port_coop_player_name(n, name, sizeof(name));
}
template <int n> void go_to_coop_friend() {
    port_coop_ask_visit(n);
    port_player_ui_close();
}
template <int n> constexpr SettingRow coop_visit_row() {
    return {"Go to Friend", "", RowKind::action, {}, {}, nullptr, nullptr, go_to_coop_friend<n>, describe_coop_player<n>, coop_friend_there<n>};
}

// The room this player would host, or is in
int get_coop_public() { return port_coop_public(); }
const Choice coop_listings[] = {{"Private", 0}, {"Public", 1}};

// The public rooms, a row for each (port_coop_public_room)
template <PortCoopRooms state> bool coop_rooms_are() { return coop_outside() && port_coop_want_rooms() == state; }
bool coop_rooms_none() {
    PortCoopPublicRoom room;
    for (int n = 0; n < PORT_COOP_ROOMS_MOST; n++)
        if (port_coop_public_room(n, &room))
            return false;
    return coop_rooms_are<PORT_COOP_ROOMS_LISTED>();
}
bool coop_never() { return false; }
template <int n> bool coop_room_there() {
    PortCoopPublicRoom room;
    return coop_outside() && port_coop_public_room(n, &room);
}
template <int n> bool coop_room_open() {
    PortCoopPublicRoom room;
    return port_coop_public_room(n, &room) && room.players < room.most;
}
template <int n> void describe_coop_public_room(int, char *out, size_t size) {
    PortCoopPublicRoom room;
    out[0] = 0;
    if (!port_coop_public_room(n, &room))
        return;
    std::snprintf(out, size, "%s, %d/%d", room.host, room.players, room.most);
}
template <int n> void join_coop_public_room() {
    PortCoopPublicRoom room;
    if (port_coop_public_room(n, &room)) {
        port_coop_ask_join(room.code);
        port_player_ui_close();
    }
}
const char *coop_choice_words(std::span<const Choice> choices, int value) {
    for (const Choice &each : choices)
        if (each.value == value)
            return port_own_text(each.label);
    return "";
}
template <int n> const char *coop_room_details() {
    static thread_local char text[320];
    PortCoopPublicRoom room;
    if (!port_coop_public_room(n, &room) || !room.rules_known)
        return "";
    std::snprintf(text, sizeof(text), "%s. %s: %s, %s: %s, %s: %s, %s: %s", room.where, port_own_text("Enemy Health"), coop_choice_words(enemy_healths, room.rules.enemy_health),
                  port_own_text("Enemy Damage"), coop_choice_words(enemy_damages, room.rules.enemy_damage),
                  port_own_text("Longest Wait"), coop_choice_words(longest_waits, room.rules.longest_wait), port_own_text("Go to Friend"),
                  coop_choice_words(on_off, room.rules.go_to_friend));
    return text;
}
template <int n> constexpr SettingRow coop_public_row() {
    return {"Join Room", kCoopJoinHelp, RowKind::action, {}, {}, nullptr, nullptr, join_coop_public_room<n>,
            describe_coop_public_room<n>, coop_room_there<n>, coop_room_open<n>, nullptr, coop_room_details<n>};
}

const SettingRow coop_rows[] = {
    {"Your Name", "What the others see over your head.", RowKind::action, {}, {}, nullptr, nullptr, type_coop_name,
     describe_coop_name, nullptr, coop_outside},
    {.label = "Room", .help = "Public rooms are listed for everyone.", .kind = RowKind::choice, .choices = coop_listings, .get = get_coop_public,
     .set = set_coop_setting<&PortSettings::coop_public>, .enabled = coop_outside},
    {"Host a Room", "Up to 3 others can join with the code. Your game is saved first.",
     RowKind::action, {}, {}, nullptr, nullptr, host_coop_room, nullptr, coop_outside, nullptr, nullptr, port_coop_status},
    {"Join with a Code",
     kCoopJoinHelp,
     RowKind::action, {}, {}, nullptr, nullptr, type_coop_code, describe_coop_code, coop_outside, nullptr, nullptr, port_coop_status},
    {"Room Code", "Copies the code. Anyone who has it can join.", RowKind::action, {}, {}, nullptr, nullptr, copy_coop_code,
     describe_coop_room, coop_inside, nullptr, nullptr, port_coop_status},
    {"Let In", "Asked to join on Discord.", RowKind::action, {}, {}, nullptr, nullptr, port_discord_let_in, describe_coop_asker, coop_asker_there},
    coop_visit_row<0>(),
    coop_visit_row<1>(),
    coop_visit_row<2>(),
    coop_player_row<0>(),
    coop_player_row<1>(),
    coop_player_row<2>(),
    {"Leave Room", "The room ends for everyone when its host leaves.", RowKind::action, {}, {}, nullptr, nullptr, port_coop_ask_leave,
     nullptr, coop_inside, nullptr, nullptr, port_coop_status},
    {"Party Display", "", RowKind::toggle, on_off, {}, get_coop_party, set_coop_setting<&PortSettings::coop_party>},
    {"Room Rules", "", RowKind::heading},
    {.label = "Enemy Health", .help = "Added for each extra player on the map.", .kind = RowKind::choice, .choices = enemy_healths,
     .get = get_enemy_health, .set = set_coop_setting<&PortSettings::coop_enemy_health>, .enabled = coop_rules_own, .note = coop_rules_note},
    {.label = "Enemy Damage", .help = "Added for each extra player on the map.", .kind = RowKind::choice, .choices = enemy_damages,
     .get = get_enemy_damage, .set = set_coop_setting<&PortSettings::coop_enemy_damage>, .enabled = coop_rules_own, .note = coop_rules_note},
    {.label = "Longest Wait", .help = "Fallen players return sooner if the friend they're watching is out of combat.", .kind = RowKind::choice,
     .choices = longest_waits, .get = get_longest_wait, .set = set_coop_setting<&PortSettings::coop_longest_wait>, .enabled = coop_rules_own,
     .note = coop_rules_note},
    {.label = "Go to Friend", .help = "Out of combat, once every 30 seconds.", .kind = RowKind::toggle,
     .choices = on_off, .get = get_go_to_friend, .set = set_coop_setting<&PortSettings::coop_go_to_friend>, .enabled = coop_rules_own,
     .note = coop_rules_note},
    {.label = "Public Rooms", .help = "", .kind = RowKind::heading, .shown = coop_outside},
    {.label = "Loading...", .help = "", .kind = RowKind::action, .shown = coop_rooms_are<PORT_COOP_ROOMS_LOADING>, .enabled = coop_never},
    {.label = "No public rooms", .help = "", .kind = RowKind::action, .shown = coop_rooms_none, .enabled = coop_never},
    {.label = "Couldn't load rooms", .help = "", .kind = RowKind::action, .shown = coop_rooms_are<PORT_COOP_ROOMS_FAILED>, .enabled = coop_never},
    {.label = "Retry", .help = "", .kind = RowKind::action, .act = port_coop_retry_rooms, .shown = coop_rooms_are<PORT_COOP_ROOMS_FAILED>},
    coop_public_row<0>(), coop_public_row<1>(), coop_public_row<2>(), coop_public_row<3>(), coop_public_row<4>(), coop_public_row<5>(),
    coop_public_row<6>(), coop_public_row<7>(), coop_public_row<8>(), coop_public_row<9>(), coop_public_row<10>(), coop_public_row<11>(),
};

const SettingTab tabs[] = {
    {"display", "Display", display_rows},       {"graphics", "Graphics", graphics_rows},
    {"controls", "Controls", controls_rows},    {"keys", "Key Bindings", binding_rows, nullptr, nullptr, binding_help},
    {"gameplay", "Gameplay", gameplay_rows},    {"interface", "Interface", interface_rows},
    {"general", "General", general_rows},       {"mods", "Mods", mod_rows_table, nullptr, mods_tab_title},
    {"coop", "Co-op", coop_rows, coop_shown},
    {"cheats", "Cheats", cheats_rows, cheats_shown},
    {"report", "Report an Issue", report_rows},
    {"quit", "Quit", quit_rows},
};

bool tab_shown(const SettingTab &tab) {
    return tab.shown == nullptr || tab.shown();
}

// The shown tab of that index among the shown tabs (the caller keeps it below tab_count())
const SettingTab &shown_tab(int shown) {
    for (const SettingTab &tab : tabs) {
        if (tab_shown(tab) && shown-- == 0) {
            return tab;
        }
    }
    return tabs[0];
}

bool row_shown(const SettingRow &row) {
    if (row.action >= 0 && !port_controls_action_used(row.action)) {
        return false; // a binding of a mod that is off
    }
    return row.shown == nullptr || row.shown();
}

// The index in the catalogue of the tab's n-th shown row
int catalogue_index(int tab, int shown) {
    std::span<const SettingRow> rows = shown_tab(tab).rows;
    for (size_t i = 0; i < rows.size(); i++) {
        if (row_shown(rows[i]) && shown-- == 0) {
            return int(i);
        }
    }
    return -1;
}

} // namespace

bool language_restart_due() {
    return language_waits();
}

std::span<const SettingTab> setting_tabs() {
    return tabs;
}

const SettingRow *find_setting_row(std::string_view tab_id, std::string_view label) {
    for (const SettingTab &tab : tabs) {
        if (tab_id != tab.id) {
            continue;
        }
        for (const SettingRow &row : tab.rows) {
            if (row.kind != RowKind::heading && label == row.label) {
                return &row;
            }
        }
    }
    return nullptr;
}

int SettingsRows::tab_count() const {
    int count = 0;
    for (const SettingTab &tab : tabs) {
        count += tab_shown(tab);
    }
    return count;
}

int SettingsRows::row_count(int tab) const {
    int count = 0;
    for (const SettingRow &row : shown_tab(tab).rows) {
        count += row_shown(row);
    }
    return count;
}

const SettingTab &SettingsRows::tab(int tab) const {
    return shown_tab(tab);
}

const SettingRow &SettingsRows::row(int tab, int row) const {
    return shown_tab(tab).rows[size_t(catalogue_index(tab, row))];
}

RowShape SettingsRows::shape(int tab, int index) const {
    return row_shape(row(tab, index));
}

void SettingsRows::choose(int tab, int index, int choice) {
    row_choose(row(tab, index), choice);
}

void SettingsRows::step(int tab, int index, int delta) {
    row_step(row(tab, index), delta);
}

void SettingsRows::activate(int tab, int index) {
    row_activate(row(tab, index));
}

bool SettingsRows::choice_enabled(int tab, int index, int choice) const {
    return row_choice_enabled(row(tab, index), choice);
}

void SettingsRows::listen(int tab, int index, int slot) {
    const SettingRow &r = row(tab, index);
    if (r.action >= 0 && slot >= 0 && slot < BINDING_SLOTS) {
        port_controls_listen(r.action, slot);
    }
}

void SettingsRows::clear(int tab, int index, int slot) {
    const SettingRow &r = row(tab, index);
    if (r.action >= 0 && slot >= 0 && slot < BINDING_SLOTS) {
        port_controls_bind(r.action, slot, BINDING_NONE);
        changed();
    }
}

bool SettingsRows::listening(int tab, int index, int slot) const {
    int action = -1, at = -1;
    return port_controls_listening(&action, &at) && action == row(tab, index).action && at == slot;
}

std::string SettingsRows::slot_text(int tab, int index, int slot) const {
    if (listening(tab, index, slot)) {
        // (the prompts along the bottom say what to press: the controller's slot is narrow)
        return slot >= BINDING_PAD_SLOT ? "Press..." : "Press a key...";
    }
    int binding = port_controls_binding(row(tab, index).action, slot);
    if (binding == BINDING_NONE) {
        return "-";
    }
    char text[64] = "";
    port_controls_binding_label(binding, text, sizeof(text));
    return text;
}

bool SettingsRows::changed_from_default(int tab, int index) const {
    const SettingRow &r = row(tab, index);
    return r.action >= 0 && !port_controls_is_default(r.action);
}

std::string SettingsRows::value_text(int tab, int index) const {
    return row_value_text(row(tab, index));
}

float SettingsRows::number_fraction(int tab, int index) const {
    return row_number_fraction(row(tab, index));
}

int SettingsRows::tab_of(const char *id) const {
    for (int t = 0; t < tab_count(); t++) {
        if (std::string_view(shown_tab(t).id) == id) {
            return t;
        }
    }
    return -1;
}

} // namespace ui
