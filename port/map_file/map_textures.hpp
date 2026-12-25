// A map's textures as the Graphics Synthesizer would hold them: the file's uploads written to a copy of its memory
// (port/gs/shared/gsn_vram.h), and pictures read out of it by the models' TEX0 words. For the map editor's export.
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "map_file.hpp"

namespace port::map {

struct Picture {
    std::uint32_t width = 0, height = 0;
    std::vector<std::uint8_t> rgba; // 4 bytes a pixel, alpha 255 opaque
};

class TextureMemory {
public:
    TextureMemory();
    // Packet `index` (0 to 5) of the map's texture packets
    void upload_map_packet(const MapFile &map, int index);
    // An object's own textures: the chunk table at `offset` in the map's file
    void upload_table(const MapFile &map, std::size_t offset);
    // One chunk's packet of such a table: a VIF DIRECT's quadword, then GIF packets
    void upload_packet(std::span<const std::uint8_t> packet) { upload_gif(packet); }
    // The picture a model's TEX0 names
    Picture picture(std::uint64_t tex0) const;

private:
    void upload_gif(std::span<const std::uint8_t> gif);

    std::vector<std::uint8_t> vram_;
};

} // namespace port::map
