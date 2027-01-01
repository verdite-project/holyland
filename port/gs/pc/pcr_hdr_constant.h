// The pipeline constant of the final passes' shaders that read the picture (shaders/pcr_hdr_picture.h): whether it is an
// HDR one (port/hdr.h), which its format says.
#pragma once

#include "command_buffer.hpp"

namespace pcr {

constexpr VkFormat HDR_PICTURE_FORMAT = VK_FORMAT_R16G16B16A16_UNORM;

// (after set_program) for a pass that reads a picture of that format. A picture of 8 bits sets none: its pipelines are
// those listed ahead (fullscreen_record)
inline void set_picture_constant(Vulkan::CommandBuffer &cmd, VkFormat picture) {
    const bool hdr = picture == HDR_PICTURE_FORMAT;
    cmd.set_specialization_constant_mask(hdr ? 1u : 0u);
    if (hdr) {
        cmd.set_specialization_constant(0, uint32_t(1));
    }
}

} // namespace pcr
