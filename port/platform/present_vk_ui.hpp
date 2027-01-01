// The player menu's triangles drawn with Vulkan (port/ui/ui_frame.hpp), in the Vulkan presenter's render pass over
// the picture (port/platform/present_vk.cpp). Its own pipeline, textures, buffers and descriptor sets, on the
// presenter's device; whichever thread presents, under video.c's present lock.
#pragma once

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include <cstdint>

#include "../ui/ui_frame.hpp"
#include "port/player_action.h"
#include "port/wii_remote.h"

struct UiVkSetup {
    PFN_vkGetInstanceProcAddr get_instance_proc_addr;
    VkInstance instance;
    VkPhysicalDevice gpu;
    VkDevice device;
    VkRenderPass pass;     // the presenter's: one colour attachment, loaded and stored
    uint32_t frames;       // command buffers in flight: each has its own vertex buffer
};

// Makes the pipeline and what it needs; false (logged) when it cannot, and the menu is then not drawn
bool ui_vk_open(const UiVkSetup &setup);
// After vkQueueWaitIdle: everything let go
void ui_vk_close();
// (the game's thread) The menu's picture drawn over every picture presented from now on, copied; nullptr: none
void ui_vk_keep(const ui::Frame *frame);
// Whether there is one: prepare and draw are then wanted for each picture
bool ui_vk_kept();
// Outside the render pass, in frame slot's command buffer once its fence has passed: the kept picture's new textures
// made and uploaded, those let go of freed once no frame in flight uses them, its vertices and indices written if the
// slot has not got them already
void ui_vk_prepare(VkCommandBuffer cmd, uint32_t slot);
// Inside the render pass, on an extent of width x height pixels: the kept picture's draws
void ui_vk_draw(VkCommandBuffer cmd, uint32_t slot, uint32_t width, uint32_t height);

// A Wii Remote's reticle over the picture, apart from the kept picture, as it moves with each picture shown and with the play
// (port/player_action.h): prepare outside the render pass (after ui_vk_prepare), with where it points, 0 to 1 across and
// down, and the window's pixels; false when it cannot be drawn. Draw inside it, at the same place
bool ui_vk_prepare_mark(VkCommandBuffer cmd, uint32_t slot, float at_x, float at_y, uint32_t width, uint32_t height);
void ui_vk_draw_mark(VkCommandBuffer cmd, uint32_t slot, float at_x, float at_y, uint32_t width, uint32_t height);
