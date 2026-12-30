# Granite (third_party/parallel-gs/Granite) with robustBufferAccess on where the GPU has it: a shader's read of a
# storage or uniform buffer, or a vertex fetch, past what is bound gives zeros or the buffer's own values, never a fault.
# AMD's GPUs bounds-check those loads in hardware anyway, so a read past a buffer hides there; NVIDIA's fault on it and
# the device is lost (issue #331: a read gigabytes past the kicks on a weapon swing at Depth High; issue #333 still
# losing the device on a swing in 0.4.3 after every read we found was held to its buffer). With this on, such a read
# draws what AMD draws instead of ending the game. KF4_ROBUST_BUFFERS=0 turns it off (to measure what it costs, or to
# see a fault). Made in Granite's checkout at configure, as the other granite_*.cmake. Run after
# kf4_granite_depth_bounds (it defines kf4_granite_edit).

function(kf4_granite_robust_buffers granite)
    kf4_granite_edit(${granite}/vulkan/context.cpp "\t\tif (pdf2.features.multiDrawIndirect)"
        "\t\tif (pdf2.features.robustBufferAccess && Util::get_environment_bool(\"KF4_ROBUST_BUFFERS\", true)) enabled_features.robustBufferAccess = VK_TRUE; // (holyland: cmake/granite_robust_buffers.cmake)" TRUE)
endfunction()
