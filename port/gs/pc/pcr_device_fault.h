// What the driver says went wrong when the GPU was lost (VK_EXT_device_fault), for the log: whether a shader read or
// wrote where nothing is, at what address, and the vendor's own words. The extension is turned on where the driver has
// it (cmake/granite_device_fault.cmake) and asked only once the device is lost.
#pragma once

#include <string>

#include <vulkan/vulkan_core.h>

namespace pcr {

// Only after a call answered VK_ERROR_DEVICE_LOST. One line for each thing the driver tells, or one that says why there
// is none. `query` is null when the extension is not on. Any thread.
std::string device_fault_text(VkDevice device, PFN_vkGetDeviceFaultInfoEXT query);

} // namespace pcr
