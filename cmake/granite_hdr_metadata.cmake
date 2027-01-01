# Granite (third_party/parallel-gs/Granite) asked for VK_EXT_hdr_metadata (an HDR window's most light, told to the screen:
# port/platform/present_vk_hdr.cpp) turns on everything it has for its own swapchains with it: present ids, present wait,
# present timing and their features, on every player's device. The port makes its own swapchain and wants the one
# extension. Made in Granite's checkout at configure, as the other granite_*.cmake. Run after kf4_granite_depth_bounds (it
# defines kf4_granite_edit).

function(kf4_granite_hdr_metadata granite)
    kf4_granite_edit(${granite}/vulkan/context.cpp "\t\tenabled_extensions.push_back(required_device_extensions[i]);"
        "\t\tif (strcmp(required_device_extensions[i], VK_EXT_HDR_METADATA_EXTENSION_NAME) == 0) continue; // (holyland: cmake/granite_hdr_metadata.cmake)" FALSE)
endfunction()
