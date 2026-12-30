# Granite (third_party/parallel-gs/Granite) with VK_EXT_device_fault on where the driver has it, so that a lost GPU can
# say why in the log (port/gs/pc/pcr_device_fault.h, issue #333). Granite turns it on by itself only with its post-mortem
# debugging (GRANITE_VULKAN_POST_MORTEM), which marks every draw. Made in Granite's checkout at configure, as the other
# granite_*.cmake. Run after kf4_granite_depth_bounds (it defines kf4_granite_edit).

function(kf4_granite_device_fault granite)
    kf4_granite_edit(${granite}/vulkan/context.cpp "\tif (has_extension(VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME))"
        "\tif (!ext.supports_post_mortem && has_extension(VK_EXT_DEVICE_FAULT_EXTENSION_NAME)) { enabled_extensions.push_back(VK_EXT_DEVICE_FAULT_EXTENSION_NAME); ADD_CHAIN(ext.fault_features_ext, FAULT_FEATURES_EXT); } // (holyland: cmake/granite_device_fault.cmake)" TRUE)
endfunction()
