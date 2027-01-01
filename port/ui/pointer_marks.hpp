// What is drawn for a Wii Remote's pointer (port/include/port/wii_remote.h), in the look of the game's HUD, its stone
// from the HUD's own picture (hud_art.hpp): a small gold stud, which turns as the player strikes, with a gold point that
// shows the way the view turns and a bead in the magic's colour; and the ghosts it leaves as it moves.
//
// A mark is painted once for a window's height (paint_mark: sprites in one texture), then laid out as triangles for each
// picture (lay_out_mark), for the player menu's pipeline (port/platform/present_vk_ui.hpp): the sprites stay, and the
// reticle's look moves and colours them. Unit tested (tests/pointer_marks_test.cpp).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "hud_art.hpp"
#include "pointer_trail.hpp"
#include "reticle_motion.hpp"
#include "ui_frame.hpp"

namespace ui {

// A square of the texture, drawn `half` HUD pixels to each side of its middle
struct MarkSprite {
    float half = 0;
    int x = 0, y = 0, side = 0; // texels
};

struct PaintedMark {
    float pixels = 1;          // the window's to one of the HUD's
    int width = 0, height = 0; // the texture's
    std::vector<uint8_t> rgba; // premultiplied
    MarkSprite body, bead, halo, way;
};

struct MarkShape {
    std::vector<Vertex> vertices; // in pixels round the place pointed at, premultiplied
    std::vector<uint32_t> indices;
};

// For a window of that height. `frame` is the HUD's (hud_art.hpp); an empty one leaves it in plain colours
PaintedMark paint_mark(const HudPicture &frame, uint32_t window_height);

MarkShape lay_out_mark(const PaintedMark &mark, const ReticleLook &look, const std::vector<Ghost> &ghosts);

} // namespace ui
