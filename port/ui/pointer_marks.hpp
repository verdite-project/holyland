// What is drawn for a Wii Remote's pointer (port/include/port/wii_remote.h), a small ember, as a light of the
// game's world and no part of its interface. It glows in the magic's colour as far as the gauge is full, flares as the
// player strikes, leans the way the view turns, and leaves a few dying sparks as it moves.
//
// A mark is painted once for a window's height (paint_mark: sprites in one texture), then laid out as triangles for each
// picture (lay_out_mark), for the player menu's pipeline (port/platform/present_vk_ui.hpp): the sprites stay, and the
// reticle's look moves and colours them. Unit tested (tests/pointer_marks_test.cpp).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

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
    MarkSprite shade, glow, core, tongue;
};

struct MarkShape {
    std::vector<Vertex> vertices; // in pixels round the place pointed at, premultiplied
    std::vector<uint32_t> indices;
};

// For a window of that height
PaintedMark paint_mark(uint32_t window_height);

MarkShape lay_out_mark(const PaintedMark &mark, const ReticleLook &look, const std::vector<Ghost> &ghosts);

} // namespace ui
