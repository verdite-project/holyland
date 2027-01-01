// The window's HDR picture drawn with Vulkan (port/include/port/hdr.h; the presenter: port/platform/present_vk.cpp).
//
// An HDR window is drawn in two steps. What the presenter draws over the picture (the bars, the counter, ImGui, the
// player menu) goes, by the same pipelines as in an ordinary window, into the overlay: an 8-bit image of the window's size,
// see-through where nothing is drawn. Then one pass over the swapchain's image puts the renderer's picture under it, white
// at the nits asked for and light above white up to the screen's most, as HDR10. The same pass in its ordinary form
// (cut at white, 8 bits) makes the picture that screenshots and the flash recorder take.
//
// On the presenter's device, under video.c's present lock, as the presenter.
#pragma once

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include <cstdint>

struct HdrVkSetup {
    PFN_vkGetInstanceProcAddr get_instance_proc_addr;
    VkInstance instance;
    VkPhysicalDevice gpu;
    VkDevice device;
    VkRenderPass pass; // the presenter's: one 8-bit colour attachment, loaded and stored
    VkFormat format;   // that attachment's
    uint32_t frames;   // command buffers in flight: each has its own set
};

// One of the module's own 8-bit images: the presenter's pass draws into it as into the swapchain's
struct HdrVkImage {
    VkImage image = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
};

// What a frame shows. picture: null, the overlay is all of it (an ordinary 8-bit picture drawn into it, opaque)
struct HdrVkDraw {
    VkImageView picture = VK_NULL_HANDLE; // RGBA16 over PORT_HDR_RANGE, in the GENERAL layout
    int x = 0, y = 0, w = 0, h = 0;       // its place in the window's pixels
    VkFilter filter = VK_FILTER_LINEAR;   // (read a pixel a pixel where it is made at that size)
    float white_nits = 0, peak_nits = 0;
    float gamma = 2.2f; // port_gamma's
};

// Makes what every window needs; false (logged) when it cannot, and the window is then never an HDR one
bool hdr_vk_open(const HdrVkSetup &setup);
// After vkQueueWaitIdle: everything let go
void hdr_vk_close();
bool hdr_vk_up();

// The HDR10 format among those a surface offers; VK_FORMAT_UNDEFINED: none
VkSurfaceFormatKHR hdr_vk_format(const VkSurfaceFormatKHR *offered, uint32_t count);

// (after vkQueueWaitIdle) For a swapchain of that format and size: its pass, pipeline and images. False (logged): none.
bool hdr_vk_fit(VkFormat swapchain, uint32_t width, uint32_t height);
// An ordinary window's gamma (port_gamma's, other than a monitor's): its picture is drawn into hdr_vk_ordinary's image in
// place of the swapchain's, and from there through the curve.
// For a window of that size: that image; false (logged once): none, and the gamma is a monitor's. Called in every frame that
// wants it: it makes the image once, and at another size only after hdr_vk_let_go_images.
bool hdr_vk_fit_ordinary(uint32_t width, uint32_t height);
// (after vkQueueWaitIdle) The images of a window that is made again
void hdr_vk_let_go_images();
// Inside the presenter's pass on the swapchain's image, width x height; hdr_vk_ordinary's image in GENERAL
void hdr_vk_draw_gamma(VkCommandBuffer cmd, uint32_t slot, float gamma, uint32_t width, uint32_t height);

// The pass the swapchain's framebuffers are made for (its image in COLOR_ATTACHMENT_OPTIMAL before and after)
VkRenderPass hdr_vk_window_pass();
// What the screen is told of the picture, where the driver takes it (VK_EXT_hdr_metadata): its most light
void hdr_vk_tell_screen(VkSwapchainKHR swapchain, float white_nits, float peak_nits);

// The image a screen shader draws an HDR picture into (present_vk_screen.hpp), the window's size, over PORT_HDR_RANGE: it is
// then the HdrVkDraw's picture. Its pass clears it to black and leaves it in the GENERAL layout, to be read by the draws
// below.
struct HdrVkShaded {
    VkImageView view = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
};
VkRenderPass hdr_vk_shaded_pass(); // (from hdr_vk_open)
HdrVkShaded hdr_vk_shaded();       // (from hdr_vk_fit)

// The overlay, and the image hdr_vk_draw_ordinary's picture is made in for screenshots
const HdrVkImage &hdr_vk_overlay();
const HdrVkImage &hdr_vk_ordinary();

// (frame slot's fence passed, before any of the draws below) What the frame's draws read
void hdr_vk_point(uint32_t slot, const HdrVkDraw &draw);
// The whole window into the swapchain's image (framebuffer, of hdr_vk_window_pass); the overlay written before it, in
// SHADER_READ_ONLY_OPTIMAL (this draw and hdr_vk_draw_ordinary_window read it)
void hdr_vk_draw_window(VkCommandBuffer cmd, uint32_t slot, const HdrVkDraw &draw, VkFramebuffer framebuffer);
// Inside the presenter's pass, on an image of width x height: the picture alone, cut at white, in its place
void hdr_vk_draw_ordinary(VkCommandBuffer cmd, uint32_t slot, const HdrVkDraw &draw, uint32_t width, uint32_t height);
// The same with the overlay over it, the whole window
void hdr_vk_draw_ordinary_window(VkCommandBuffer cmd, uint32_t slot, const HdrVkDraw &draw, uint32_t width,
                                 uint32_t height);
