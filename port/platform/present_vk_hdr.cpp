// The window's HDR picture drawn with Vulkan (port/platform/present_vk_hdr.hpp).
#include "present_vk_hdr.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

#include "port/hdr.h"
#include "shaders/hdr_spirv.h"
#include "shaders/screen_spirv.h"

namespace {

#define HDR_DEVICE_FUNCTIONS(X)                                                                                        \
    X(vkCreateImage)                                                                                                   \
    X(vkDestroyImage)                                                                                                  \
    X(vkCreateImageView)                                                                                               \
    X(vkDestroyImageView)                                                                                              \
    X(vkCreateFramebuffer)                                                                                             \
    X(vkDestroyFramebuffer)                                                                                            \
    X(vkCreateRenderPass)                                                                                              \
    X(vkDestroyRenderPass)                                                                                             \
    X(vkCreateSampler)                                                                                                 \
    X(vkDestroySampler)                                                                                                \
    X(vkAllocateMemory)                                                                                                \
    X(vkFreeMemory)                                                                                                    \
    X(vkBindImageMemory)                                                                                               \
    X(vkGetImageMemoryRequirements)                                                                                    \
    X(vkCreateShaderModule)                                                                                            \
    X(vkDestroyShaderModule)                                                                                           \
    X(vkCreateDescriptorSetLayout)                                                                                     \
    X(vkDestroyDescriptorSetLayout)                                                                                    \
    X(vkCreateDescriptorPool)                                                                                          \
    X(vkDestroyDescriptorPool)                                                                                         \
    X(vkAllocateDescriptorSets)                                                                                        \
    X(vkUpdateDescriptorSets)                                                                                          \
    X(vkCreatePipelineLayout)                                                                                          \
    X(vkDestroyPipelineLayout)                                                                                         \
    X(vkCreateGraphicsPipelines)                                                                                       \
    X(vkDestroyPipeline)                                                                                               \
    X(vkCmdBeginRenderPass)                                                                                            \
    X(vkCmdEndRenderPass)                                                                                              \
    X(vkCmdBindPipeline)                                                                                               \
    X(vkCmdBindDescriptorSets)                                                                                         \
    X(vkCmdSetViewport)                                                                                                \
    X(vkCmdSetScissor)                                                                                                 \
    X(vkCmdPushConstants)                                                                                              \
    X(vkCmdDraw)

#define DECLARE(name) PFN_##name name = nullptr;
struct Functions {
    PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties = nullptr;
    PFN_vkSetHdrMetadataEXT vkSetHdrMetadataEXT = nullptr; // (null: not the driver's)
    HDR_DEVICE_FUNCTIONS(DECLARE)
};
#undef DECLARE

const uint32_t MAX_SLOTS = 4;

// The push constants of shaders/hdr_encode.frag
struct Constants {
    float place[4];
    float range;
    float white_nits;
    float peak_nits;
    float gamma;
    uint32_t shown;
};
const uint32_t SHOWN_PICTURE = 1, SHOWN_OVERLAY = 2;

// A screen shader's picture: as the renderer's own HDR ones (pcr_hdr_constant.h's HDR_PICTURE_FORMAT)
const VkFormat SHADED_FORMAT = VK_FORMAT_R16G16B16A16_UNORM;

struct OwnImage {
    HdrVkImage shown; // (what the presenter gets)
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

struct Drawer {
    bool up = false;
    Functions vk;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memory_types = {};
    VkRenderPass ordinary_pass = VK_NULL_HANDLE; // (the presenter's)
    VkFormat ordinary_format = VK_FORMAT_UNDEFINED;
    uint32_t frames = 0;
    VkSampler nearest = VK_NULL_HANDLE, linear = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, MAX_SLOTS> sets = {};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline ordinary_pipeline = VK_NULL_HANDLE;
    VkRenderPass shaded_pass = VK_NULL_HANDLE; // (a screen shader's, into shaded)
    // the swapchain's (hdr_vk_fit)
    VkFormat window_format = VK_FORMAT_UNDEFINED;
    VkRenderPass window_pass = VK_NULL_HANDLE;
    VkPipeline window_pipeline = VK_NULL_HANDLE;
    uint32_t width = 0, height = 0;
    OwnImage overlay, ordinary, shaded;
    bool ordinary_failed = false; // (hdr_vk_fit_ordinary: not tried again in this window)
};
Drawer d;

int memory_type(uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < d.memory_types.memoryTypeCount; i++) {
        if ((bits & (1u << i)) && (d.memory_types.memoryTypes[i].propertyFlags & want) == want) {
            return int(i);
        }
    }
    return -1;
}

void free_image(OwnImage &i) {
    if (i.shown.framebuffer != VK_NULL_HANDLE) {
        d.vk.vkDestroyFramebuffer(d.device, i.shown.framebuffer, nullptr);
    }
    if (i.view != VK_NULL_HANDLE) {
        d.vk.vkDestroyImageView(d.device, i.view, nullptr);
    }
    if (i.shown.image != VK_NULL_HANDLE) {
        d.vk.vkDestroyImage(d.device, i.shown.image, nullptr);
    }
    if (i.memory != VK_NULL_HANDLE) {
        d.vk.vkFreeMemory(d.device, i.memory, nullptr);
    }
    i = OwnImage();
}

// An image of the format that pass draws into, copied to and from as the swapchain's are, and read by the shader
bool make_image(OwnImage &i, VkFormat format, VkRenderPass pass, uint32_t width, uint32_t height) {
    VkImageCreateInfo info = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {width, height, 1};
    info.mipLevels = 1;
    info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                 VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (d.vk.vkCreateImage(d.device, &info, nullptr, &i.shown.image) != VK_SUCCESS) {
        i.shown.image = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryRequirements req;
    d.vk.vkGetImageMemoryRequirements(d.device, i.shown.image, &req);
    const int type = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkMemoryAllocateInfo alloc = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = uint32_t(type);
    if (type < 0 || d.vk.vkAllocateMemory(d.device, &alloc, nullptr, &i.memory) != VK_SUCCESS) {
        i.memory = VK_NULL_HANDLE;
        return false;
    }
    if (d.vk.vkBindImageMemory(d.device, i.shown.image, i.memory, 0) != VK_SUCCESS) {
        return false;
    }
    VkImageViewCreateInfo view = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = i.shown.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (d.vk.vkCreateImageView(d.device, &view, nullptr, &i.view) != VK_SUCCESS) {
        i.view = VK_NULL_HANDLE;
        return false;
    }
    VkFramebufferCreateInfo fb = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fb.renderPass = pass;
    fb.attachmentCount = 1;
    fb.pAttachments = &i.view;
    fb.width = width;
    fb.height = height;
    fb.layers = 1;
    if (d.vk.vkCreateFramebuffer(d.device, &fb, nullptr, &i.shown.framebuffer) != VK_SUCCESS) {
        i.shown.framebuffer = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool make_sampler(VkFilter filter, VkSampler *made) {
    VkSamplerCreateInfo sampler = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = filter;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (d.vk.vkCreateSampler(d.device, &sampler, nullptr, made) != VK_SUCCESS) {
        *made = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool make_layouts() {
    VkDescriptorSetLayoutBinding bindings[2] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo set_layout = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set_layout.bindingCount = 2;
    set_layout.pBindings = bindings;
    if (d.vk.vkCreateDescriptorSetLayout(d.device, &set_layout, nullptr, &d.set_layout) != VK_SUCCESS) {
        d.set_layout = VK_NULL_HANDLE;
        return false;
    }
    VkDescriptorPoolSize pool_size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * d.frames};
    VkDescriptorPoolCreateInfo pool = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = d.frames;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &pool_size;
    if (d.vk.vkCreateDescriptorPool(d.device, &pool, nullptr, &d.pool) != VK_SUCCESS) {
        d.pool = VK_NULL_HANDLE;
        return false;
    }
    std::array<VkDescriptorSetLayout, MAX_SLOTS> layouts;
    layouts.fill(d.set_layout);
    VkDescriptorSetAllocateInfo alloc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = d.pool;
    alloc.descriptorSetCount = d.frames;
    alloc.pSetLayouts = layouts.data();
    if (d.vk.vkAllocateDescriptorSets(d.device, &alloc, d.sets.data()) != VK_SUCCESS) {
        return false;
    }
    VkPushConstantRange push = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Constants)};
    VkPipelineLayoutCreateInfo layout = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &d.set_layout;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    if (d.vk.vkCreatePipelineLayout(d.device, &layout, nullptr, &d.layout) != VK_SUCCESS) {
        d.layout = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

VkShaderModule make_shader(const uint32_t *code, size_t bytes) {
    VkShaderModuleCreateInfo info = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = bytes;
    info.pCode = code;
    VkShaderModule made = VK_NULL_HANDLE;
    return d.vk.vkCreateShaderModule(d.device, &info, nullptr, &made) == VK_SUCCESS ? made : VK_NULL_HANDLE;
}

// hdr_encode.frag over the whole of pass's image; hdr10: its constant
VkPipeline make_pipeline(VkRenderPass pass, VkBool32 hdr10) {
    VkShaderModule vert = make_shader(fullscreen_vert_spirv, sizeof(fullscreen_vert_spirv));
    VkShaderModule frag = make_shader(hdr_encode_frag_spirv, sizeof(hdr_encode_frag_spirv));
    VkSpecializationMapEntry entry = {0, 0, sizeof(hdr10)};
    VkSpecializationInfo constant = {1, &entry, sizeof(hdr10), &hdr10};
    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                 {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";
    stages[1].pSpecializationInfo = &constant;
    VkPipelineVertexInputStateCreateInfo input = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo assembly = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisample = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState blend = {};
    blend.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blending = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blending.attachmentCount = 1;
    blending.pAttachments = &blend;
    const VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamic_states;
    VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pColorBlendState = &blending;
    info.pDynamicState = &dynamic;
    info.layout = d.layout;
    info.renderPass = pass;
    VkPipeline made = VK_NULL_HANDLE;
    if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE ||
        d.vk.vkCreateGraphicsPipelines(d.device, VK_NULL_HANDLE, 1, &info, nullptr, &made) != VK_SUCCESS) {
        made = VK_NULL_HANDLE;
    }
    if (vert != VK_NULL_HANDLE) {
        d.vk.vkDestroyShaderModule(d.device, vert, nullptr);
    }
    if (frag != VK_NULL_HANDLE) {
        d.vk.vkDestroyShaderModule(d.device, frag, nullptr);
    }
    return made;
}

// The swapchain's pass: written whole
VkRenderPass make_window_pass(VkFormat format) {
    VkAttachmentDescription colour = {};
    colour.format = format;
    colour.samples = VK_SAMPLE_COUNT_1_BIT;
    colour.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colour.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colour.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colour.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colour.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &ref;
    VkRenderPassCreateInfo info = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = 1;
    info.pAttachments = &colour;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    VkRenderPass made = VK_NULL_HANDLE;
    return d.vk.vkCreateRenderPass(d.device, &info, nullptr, &made) == VK_SUCCESS ? made : VK_NULL_HANDLE;
}

// A screen shader's pass: cleared, then read by this module's shader
VkRenderPass make_shaded_pass() {
    VkAttachmentDescription colour = {};
    colour.format = SHADED_FORMAT;
    colour.samples = VK_SAMPLE_COUNT_1_BIT;
    colour.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colour.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colour.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colour.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colour.finalLayout = VK_IMAGE_LAYOUT_GENERAL;
    VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &ref;
    // (the frame before read it, in the same queue; this one's draws read it after)
    VkSubpassDependency around[2] = {};
    around[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    around[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    around[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    around[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    around[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    around[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    around[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    around[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    around[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    around[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    VkRenderPassCreateInfo info = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    info.attachmentCount = 1;
    info.pAttachments = &colour;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 2;
    info.pDependencies = around;
    VkRenderPass made = VK_NULL_HANDLE;
    return d.vk.vkCreateRenderPass(d.device, &info, nullptr, &made) == VK_SUCCESS ? made : VK_NULL_HANDLE;
}

void free_images() {
    free_image(d.overlay);
    free_image(d.ordinary);
    free_image(d.shaded);
}

void free_window() {
    if (d.window_pipeline != VK_NULL_HANDLE) {
        d.vk.vkDestroyPipeline(d.device, d.window_pipeline, nullptr);
    }
    if (d.window_pass != VK_NULL_HANDLE) {
        d.vk.vkDestroyRenderPass(d.device, d.window_pass, nullptr);
    }
    d.window_pipeline = VK_NULL_HANDLE;
    d.window_pass = VK_NULL_HANDLE;
    d.window_format = VK_FORMAT_UNDEFINED;
}

// range: what the picture is over
void draw_shown(VkCommandBuffer cmd, VkPipeline pipeline, uint32_t slot, const HdrVkDraw &draw, uint32_t shown, float range,
                const VkRect2D &scissor, uint32_t width, uint32_t height) {
    const Constants constants = {{float(draw.x), float(draw.y), float(draw.w), float(draw.h)},
                                 range,
                                 draw.white_nits,
                                 draw.peak_nits,
                                 draw.gamma,
                                 shown};
    VkViewport viewport = {0, 0, float(width), float(height), 0, 1};
    d.vk.vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    d.vk.vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, d.layout, 0, 1, &d.sets[slot], 0, nullptr);
    d.vk.vkCmdSetViewport(cmd, 0, 1, &viewport);
    d.vk.vkCmdSetScissor(cmd, 0, 1, &scissor);
    d.vk.vkCmdPushConstants(cmd, d.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(constants), &constants);
    d.vk.vkCmdDraw(cmd, 3, 1, 0, 0);
}

uint32_t picture_bit(const HdrVkDraw &draw) {
    return draw.picture != VK_NULL_HANDLE && draw.w > 0 && draw.h > 0 ? SHOWN_PICTURE : 0;
}

} // namespace

bool hdr_vk_open(const HdrVkSetup &setup) {
    hdr_vk_close();
    if (setup.frames == 0 || setup.frames > MAX_SLOTS) {
        return false;
    }
    d.device = setup.device;
    d.frames = setup.frames;
    d.ordinary_pass = setup.pass;
    d.ordinary_format = setup.format;
    auto get_device = PFN_vkGetDeviceProcAddr(setup.get_instance_proc_addr(setup.instance, "vkGetDeviceProcAddr"));
    d.vk.vkGetPhysicalDeviceMemoryProperties = PFN_vkGetPhysicalDeviceMemoryProperties(
        setup.get_instance_proc_addr(setup.instance, "vkGetPhysicalDeviceMemoryProperties"));
    bool loaded = get_device != nullptr && d.vk.vkGetPhysicalDeviceMemoryProperties != nullptr;
#define LOAD(name)                                                                                                     \
    if (loaded) {                                                                                                      \
        d.vk.name = PFN_##name(get_device(d.device, #name));                                                           \
        loaded = d.vk.name != nullptr;                                                                                 \
    }
    HDR_DEVICE_FUNCTIONS(LOAD)
#undef LOAD
    if (!loaded) {
        std::fprintf(stderr, "[hdr] Vulkan's functions could not be loaded: no HDR\n");
        d = Drawer();
        return false;
    }
    d.vk.vkSetHdrMetadataEXT = PFN_vkSetHdrMetadataEXT(get_device(d.device, "vkSetHdrMetadataEXT"));
    d.vk.vkGetPhysicalDeviceMemoryProperties(setup.gpu, &d.memory_types);
    d.up = true; // (from here hdr_vk_close frees what was made)
    if (!make_sampler(VK_FILTER_NEAREST, &d.nearest) || !make_sampler(VK_FILTER_LINEAR, &d.linear) || !make_layouts() ||
        (d.shaded_pass = make_shaded_pass()) == VK_NULL_HANDLE ||
        (d.ordinary_pipeline = make_pipeline(d.ordinary_pass, VK_FALSE)) == VK_NULL_HANDLE) {
        std::fprintf(stderr, "[hdr] the HDR window's pipeline could not be made: no HDR\n");
        hdr_vk_close();
        return false;
    }
    return true;
}

void hdr_vk_close() {
    if (!d.up) {
        return;
    }
    free_images();
    free_window();
    if (d.shaded_pass != VK_NULL_HANDLE) {
        d.vk.vkDestroyRenderPass(d.device, d.shaded_pass, nullptr);
    }
    if (d.ordinary_pipeline != VK_NULL_HANDLE) {
        d.vk.vkDestroyPipeline(d.device, d.ordinary_pipeline, nullptr);
    }
    if (d.layout != VK_NULL_HANDLE) {
        d.vk.vkDestroyPipelineLayout(d.device, d.layout, nullptr);
    }
    if (d.pool != VK_NULL_HANDLE) {
        d.vk.vkDestroyDescriptorPool(d.device, d.pool, nullptr); // (its sets with it)
    }
    if (d.set_layout != VK_NULL_HANDLE) {
        d.vk.vkDestroyDescriptorSetLayout(d.device, d.set_layout, nullptr);
    }
    for (VkSampler sampler : {d.nearest, d.linear}) {
        if (sampler != VK_NULL_HANDLE) {
            d.vk.vkDestroySampler(d.device, sampler, nullptr);
        }
    }
    d = Drawer();
}

bool hdr_vk_up() {
    return d.up;
}

VkSurfaceFormatKHR hdr_vk_format(const VkSurfaceFormatKHR *offered, uint32_t count) {
    for (VkFormat want : {VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_A2R10G10B10_UNORM_PACK32}) {
        for (uint32_t i = 0; i < count; i++) {
            if (offered[i].format == want && offered[i].colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT) {
                return offered[i];
            }
        }
    }
    return {VK_FORMAT_UNDEFINED, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
}

bool hdr_vk_fit(VkFormat swapchain, uint32_t width, uint32_t height) {
    if (!d.up) {
        return false;
    }
    if (d.window_format != swapchain) {
        free_window();
        d.window_pass = make_window_pass(swapchain);
        d.window_pipeline = d.window_pass != VK_NULL_HANDLE ? make_pipeline(d.window_pass, VK_TRUE) : VK_NULL_HANDLE;
        if (d.window_pipeline == VK_NULL_HANDLE) {
            free_window();
            std::fprintf(stderr, "[hdr] the HDR window's pass could not be made\n");
            return false;
        }
        d.window_format = swapchain;
    }
    if (d.overlay.shown.image != VK_NULL_HANDLE && d.width == width && d.height == height) {
        return true;
    }
    free_images();
    if (!make_image(d.overlay, d.ordinary_format, d.ordinary_pass, width, height) ||
        !make_image(d.ordinary, d.ordinary_format, d.ordinary_pass, width, height) ||
        !make_image(d.shaded, SHADED_FORMAT, d.shaded_pass, width, height)) {
        free_images();
        std::fprintf(stderr, "[hdr] no images for an HDR window of %ux%u\n", width, height);
        return false;
    }
    d.width = width;
    d.height = height;
    return true;
}

VkRenderPass hdr_vk_window_pass() {
    return d.window_pass;
}

void hdr_vk_tell_screen(VkSwapchainKHR swapchain, float white_nits, float peak_nits) {
    if (!d.up || d.vk.vkSetHdrMetadataEXT == nullptr) {
        return;
    }
    VkHdrMetadataEXT told = {VK_STRUCTURE_TYPE_HDR_METADATA_EXT};
    // (BT.709's primaries: the colours the game has)
    told.displayPrimaryRed = {0.640f, 0.330f};
    told.displayPrimaryGreen = {0.300f, 0.600f};
    told.displayPrimaryBlue = {0.150f, 0.060f};
    told.whitePoint = {0.3127f, 0.3290f};
    told.maxLuminance = told.maxContentLightLevel = peak_nits;
    told.minLuminance = 0.0f;
    told.maxFrameAverageLightLevel = white_nits;
    d.vk.vkSetHdrMetadataEXT(d.device, 1, &swapchain, &told);
}

VkRenderPass hdr_vk_shaded_pass() {
    return d.shaded_pass;
}

HdrVkShaded hdr_vk_shaded() {
    return {d.shaded.view, d.shaded.shown.framebuffer};
}

bool hdr_vk_fit_ordinary(uint32_t width, uint32_t height) {
    if (d.ordinary.shown.framebuffer != VK_NULL_HANDLE) {
        return d.width == width && d.height == height;
    }
    if (!d.up || d.ordinary_failed) {
        return false;
    }
    if (!make_image(d.ordinary, d.ordinary_format, d.ordinary_pass, width, height)) {
        free_image(d.ordinary);
        d.ordinary_failed = true;
        std::fprintf(stderr, "[hdr] no image for a gamma other than a monitor's\n");
        return false;
    }
    d.width = width;
    d.height = height;
    return true;
}

void hdr_vk_let_go_images() {
    if (d.up) {
        free_images();
        d.ordinary_failed = false;
    }
}

void hdr_vk_draw_gamma(VkCommandBuffer cmd, uint32_t slot, float gamma, uint32_t width, uint32_t height) {
    HdrVkDraw draw;
    draw.picture = d.ordinary.view;
    draw.w = int(width);
    draw.h = int(height);
    draw.filter = VK_FILTER_NEAREST;
    draw.gamma = gamma;
    if (!d.up || slot >= d.frames || draw.picture == VK_NULL_HANDLE) {
        return;
    }
    hdr_vk_point(slot, draw);
    const VkRect2D all = {{0, 0}, {width, height}};
    draw_shown(cmd, d.ordinary_pipeline, slot, draw, SHOWN_PICTURE, 1.0f, all, width, height);
}

const HdrVkImage &hdr_vk_overlay() {
    return d.overlay.shown;
}

const HdrVkImage &hdr_vk_ordinary() {
    return d.ordinary.shown;
}

void hdr_vk_point(uint32_t slot, const HdrVkDraw &draw) {
    if (!d.up || slot >= d.frames || (draw.picture == VK_NULL_HANDLE && d.overlay.view == VK_NULL_HANDLE)) {
        return;
    }
    // (both bindings always point at something: the overlay where there is no picture, the picture where there is no
    // overlay, an ordinary window's)
    const VkDescriptorImageInfo picture = {draw.filter == VK_FILTER_LINEAR ? d.linear : d.nearest, draw.picture,
                                           VK_IMAGE_LAYOUT_GENERAL};
    const VkDescriptorImageInfo overlay = {d.nearest, d.overlay.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    const VkDescriptorImageInfo images[2] = {draw.picture != VK_NULL_HANDLE ? picture : overlay,
                                             d.overlay.view != VK_NULL_HANDLE ? overlay : picture};
    VkWriteDescriptorSet write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = d.sets[slot];
    write.dstBinding = 0;
    write.descriptorCount = 2; // (on into binding 1)
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = images;
    d.vk.vkUpdateDescriptorSets(d.device, 1, &write, 0, nullptr);
}

void hdr_vk_draw_window(VkCommandBuffer cmd, uint32_t slot, const HdrVkDraw &draw, VkFramebuffer framebuffer) {
    if (!d.up || slot >= d.frames || d.window_pipeline == VK_NULL_HANDLE) {
        return;
    }
    VkRenderPassBeginInfo pass = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    pass.renderPass = d.window_pass;
    pass.framebuffer = framebuffer;
    pass.renderArea.extent = {d.width, d.height};
    d.vk.vkCmdBeginRenderPass(cmd, &pass, VK_SUBPASS_CONTENTS_INLINE);
    draw_shown(cmd, d.window_pipeline, slot, draw, picture_bit(draw) | SHOWN_OVERLAY, PORT_HDR_RANGE, pass.renderArea, d.width, d.height);
    d.vk.vkCmdEndRenderPass(cmd);
}

void hdr_vk_draw_ordinary(VkCommandBuffer cmd, uint32_t slot, const HdrVkDraw &draw, uint32_t width, uint32_t height) {
    if (!d.up || slot >= d.frames || picture_bit(draw) == 0) {
        return;
    }
    const int x0 = std::max(draw.x, 0), y0 = std::max(draw.y, 0);
    const int x1 = std::min(draw.x + draw.w, int(width)), y1 = std::min(draw.y + draw.h, int(height));
    const VkRect2D scissor = {{x0, y0}, {uint32_t(std::max(x1 - x0, 0)), uint32_t(std::max(y1 - y0, 0))}};
    draw_shown(cmd, d.ordinary_pipeline, slot, draw, SHOWN_PICTURE, PORT_HDR_RANGE, scissor, width, height);
}

void hdr_vk_draw_ordinary_window(VkCommandBuffer cmd, uint32_t slot, const HdrVkDraw &draw, uint32_t width,
                                 uint32_t height) {
    if (!d.up || slot >= d.frames) {
        return;
    }
    const VkRect2D all = {{0, 0}, {width, height}};
    draw_shown(cmd, d.ordinary_pipeline, slot, draw, picture_bit(draw) | SHOWN_OVERLAY, PORT_HDR_RANGE, all, width, height);
}
