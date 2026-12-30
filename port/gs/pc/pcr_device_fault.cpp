#include "pcr_device_fault.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <vector>

namespace pcr {

namespace {

const char *kind_of(VkDeviceFaultAddressTypeEXT type) {
    switch (type) {
    case VK_DEVICE_FAULT_ADDRESS_TYPE_NONE_EXT: return "no address";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_READ_INVALID_EXT: return "a bad read";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_WRITE_INVALID_EXT: return "a bad write";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_EXECUTE_INVALID_EXT: return "a bad jump";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_UNKNOWN_EXT: return "the instruction (perhaps)";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_INVALID_EXT: return "a bad instruction";
    case VK_DEVICE_FAULT_ADDRESS_TYPE_INSTRUCTION_POINTER_FAULT_EXT: return "the instruction at fault";
    default: return "an address";
    }
}

// a driver's text, which may fill its array with no end
template <std::size_t N> std::string text_of(const char (&text)[N]) {
    return std::string(text, std::find(text, text + N, '\0'));
}

} // namespace

std::string device_fault_text(VkDevice device, PFN_vkGetDeviceFaultInfoEXT query) {
    if (query == nullptr)
        return "the driver cannot say why (no VK_EXT_device_fault)\n";
    VkDeviceFaultCountsEXT counts = {};
    counts.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT;
    if (query(device, &counts, nullptr) < 0)
        return "the driver did not say why\n";
    std::vector<VkDeviceFaultAddressInfoEXT> addresses(counts.addressInfoCount);
    std::vector<VkDeviceFaultVendorInfoEXT> vendor(counts.vendorInfoCount);
    VkDeviceFaultInfoEXT info = {};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT;
    info.pAddressInfos = addresses.data();
    info.pVendorInfos = vendor.data();
    counts.vendorBinarySize = 0; // (a dump for the vendor's own tools: not asked for)
    if (query(device, &counts, &info) < 0) // (VK_INCOMPLETE is an answer)
        return "the driver did not say why\n";
    addresses.resize(std::min<std::size_t>(addresses.size(), counts.addressInfoCount));
    vendor.resize(std::min<std::size_t>(vendor.size(), counts.vendorInfoCount));

    std::string out = "the driver says: " + text_of(info.description) + "\n";
    char line[160];
    for (const VkDeviceFaultAddressInfoEXT &at : addresses) {
        std::snprintf(line, sizeof(line), "  %s: 0x%" PRIx64 " (to 0x%" PRIx64 ")\n", kind_of(at.addressType),
                      std::uint64_t(at.reportedAddress), std::uint64_t(at.addressPrecision));
        out += line;
    }
    for (const VkDeviceFaultVendorInfoEXT &says : vendor) {
        std::snprintf(line, sizeof(line), " (code 0x%" PRIx64 ", data 0x%" PRIx64 ")\n",
                      std::uint64_t(says.vendorFaultCode), std::uint64_t(says.vendorFaultData));
        out += "  " + text_of(says.description) + line;
    }
    return out;
}

} // namespace pcr
