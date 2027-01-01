// What is drawn for a Wii Remote's pointer (port/include/port/wii_remote.h), as triangles for the player menu's pipeline
// (port/platform/present_vk_ui.hpp): a ring with a dot for the reticle, an arrow for the menus. Each in pale gold with
// a dark edge, its sides smoothed over a pixel, round the place pointed at (0, 0). Unit tested
// (tests/pointer_marks_test.cpp).
#pragma once

#include <cstdint>
#include <vector>

#include "ui_frame.hpp"

namespace ui {

struct MarkShape {
    std::vector<Vertex> vertices; // in pixels, premultiplied
    std::vector<uint32_t> indices;
};

// For a window of that height
MarkShape reticle_shape(uint32_t window_height);
MarkShape arrow_shape(uint32_t window_height);

} // namespace ui
