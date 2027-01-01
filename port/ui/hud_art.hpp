// The game's HUD frame (in gage.tx2 on the player's disc) for what the port draws in the HUD's look: the pointer's reticle
// (pointer_marks.hpp). Nothing of the game's is carried in the port. Unit tested (tests/hud_art_test.cpp).
// C++17, for the presenter.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace ui {

// A picture as the file has it, rows top first, its alpha as 0 to 255. One without texels is a picture that is not there.
struct HudPicture {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;

    bool empty() const { return rgba.empty(); }
    // The colour at a place in texels, between the four nearest, each channel 0 to 1; nothing but white when empty
    std::array<float, 4> at(float u, float v) const;
};

// The stone and gold round the HUD's orb and bars (256 x 128), from the file's bytes; nullopt unless it is there, whole
std::optional<HudPicture> decode_hud_frame(const std::vector<uint8_t> &tx2);

// (the game's thread) From the disc. nullopt while there is no disc with the file; an empty picture, and a line in the
// log, when it cannot be used
std::optional<HudPicture> load_hud_frame();

} // namespace ui
