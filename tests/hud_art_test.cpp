// port/ui/hud_art.cpp: the HUD's frame from a made-up gage.tx2, and nothing from one that is cut short or spoilt
#include "hud_art.hpp"

#include <cmath>
#include <cstdio>

extern "C" {
// (the disc is not read here)
int port_disc_find_member(const char *, uint32_t *, uint32_t *) {
    return 0;
}
int port_disc_read(uint32_t, uint32_t, void *) {
    return 0;
}
}

namespace {
int failures = 0;
#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            std::printf("FAIL %s:%d: %s\\n", __FILE__, __LINE__, #cond);                                                \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

void add_u64(std::vector<uint8_t> &out, uint64_t value) {
    for (int i = 0; i < 8; i++) {
        out.push_back(uint8_t(value >> (8 * i)));
    }
}

// A picture sent to GS memory: the registers' packet, then the image's
void add_transfer(std::vector<uint8_t> &out, uint32_t to, uint32_t format, uint32_t width, uint32_t height,
                  const std::vector<uint8_t> &data) {
    add_u64(out, 2); // two registers
    add_u64(out, 0xE);
    add_u64(out, uint64_t(to) << 32 | uint64_t(format) << 56);
    add_u64(out, 0x50);
    add_u64(out, uint64_t(width) | uint64_t(height) << 32);
    add_u64(out, 0x52);
    add_u64(out, uint64_t(data.size() / 16) | uint64_t(2) << 58);
    add_u64(out, 0);
    out.insert(out.end(), data.begin(), data.end());
}

// Three textures of 4 x 4: index 8 at their first texel, 1 at the rest. Colour n is {n, texture, 0, 0x40}
std::vector<uint8_t> made_up_file() {
    std::vector<uint8_t> file(16 + 3 * 16);
    file[4] = 3;
    const uint32_t places[3] = {0x3640, 0x3700, 0x3540};
    for (uint8_t t = 0; t < 3; t++) {
        const size_t at = file.size();
        file[16 + t * 16u] = uint8_t(at);
        file[17 + t * 16u] = uint8_t(at >> 8);
        file.resize(at + 32);
        std::vector<uint8_t> indices(16, 1), colours(1024);
        indices[0] = 8;
        for (size_t n = 0; n < 256; n++) {
            const size_t slot = (n & ~size_t(0x18)) | (n & 8) << 1 | (n & 16) >> 1;
            colours[slot * 4] = uint8_t(n);
            colours[slot * 4 + 1] = t;
            colours[slot * 4 + 3] = 0x40;
        }
        add_transfer(file, places[t], 0x13, 4, 4, indices);
        add_transfer(file, 0x3ED0, 0, 16, 16, colours);
    }
    return file;
}

void whole_file() {
    const std::optional<ui::HudPicture> frame = ui::decode_hud_frame(made_up_file());
    CHECK(frame.has_value());
    if (!frame) {
        return;
    }
    CHECK(frame->width == 4 && frame->height == 4 && frame->rgba.size() == 64);
    CHECK(frame->rgba[0] == 8 && frame->rgba[4] == 1 && frame->rgba[3] == 0x80);
    CHECK(frame->rgba[1] == 0);
    CHECK(std::fabs(frame->at(0.5f, 0.5f)[0] * 255 - 8) < 0.01f);
    CHECK(std::fabs(frame->at(1.0f, 0.5f)[0] * 255 - 4.5f) < 0.01f); // (between the two)
    CHECK(std::fabs(frame->at(-50, 900)[0] * 255 - 1) < 0.01f);      // (past the edge: the edge)
}

void spoilt_files() {
    const std::vector<uint8_t> file = made_up_file();
    const size_t last = size_t(file[48]) | size_t(file[49]) << 8;
    for (size_t size = 0; size < file.size(); size++) {
        const std::vector<uint8_t> cut(file.begin(), file.begin() + ptrdiff_t(size)); // (its own memory, for ASan)
        // (the frame is the first texture: only the last one may be cut short, which nothing is read from)
        CHECK(ui::decode_hud_frame(cut).has_value() == (size >= last));
    }
    uint32_t random = 1;
    for (int i = 0; i < 20000; i++) {
        std::vector<uint8_t> spoilt = file;
        for (int j = 0; j < 4; j++) {
            random = random * 1664525 + 1013904223;
            spoilt[(random >> 8) % (j < 2 ? 200 : spoilt.size())] = uint8_t(random >> 24);
        }
        ui::decode_hud_frame(spoilt); // (nothing read past it)
    }
}
} // namespace

int main() {
    whole_file();
    spoilt_files();
    CHECK(!ui::load_hud_frame());
    std::printf(failures != 0 ? "%d failed\n" : "hud_art: all passed\n", failures);
    return failures != 0;
}
