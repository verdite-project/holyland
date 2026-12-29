// pcr_device_fault_test.cpp: what the log says of a lost GPU (port/gs/pc/pcr_device_fault.h), from drivers made here
#include <cstdio>
#include <cstring>

#include "pcr_device_fault.h"

namespace {

int failures;

void check(bool good, const char *what) {
    if (!good) {
        std::printf("failed: %s\n", what);
        failures++;
    }
}

VKAPI_ATTR VkResult VKAPI_CALL says_nothing(VkDevice, VkDeviceFaultCountsEXT *, VkDeviceFaultInfoEXT *) {
    return VK_ERROR_UNKNOWN;
}

// one address and one vendor line, the last with no end to its text; fewer addresses than it first said
VKAPI_ATTR VkResult VKAPI_CALL bad_read(VkDevice, VkDeviceFaultCountsEXT *counts, VkDeviceFaultInfoEXT *info) {
    if (info == nullptr) {
        counts->addressInfoCount = 2;
        counts->vendorInfoCount = 1;
        counts->vendorBinarySize = 100;
        return VK_SUCCESS;
    }
    counts->addressInfoCount = 1;
    std::strcpy(info->description, "MMU fault");
    info->pAddressInfos[0] = {VK_DEVICE_FAULT_ADDRESS_TYPE_READ_INVALID_EXT, 0x1234000, 0x1000};
    std::memset(info->pVendorInfos[0].description, 'x', sizeof(info->pVendorInfos[0].description));
    info->pVendorInfos[0].vendorFaultCode = 7;
    return counts->vendorBinarySize == 0 && info->pVendorBinaryData == nullptr ? VK_INCOMPLETE : VK_ERROR_UNKNOWN;
}

} // namespace

int main() {
    std::string text = pcr::device_fault_text(VK_NULL_HANDLE, bad_read);
    check(text.find("the driver says: MMU fault\n  a bad read: 0x1234000 (to 0x1000)\n  xxx") != std::string::npos,
          "the description and the address");
    check(text.find("no address") == std::string::npos, "an address the driver dropped is not shown");
    check(text.find("x (code 0x7, data 0x0)\n") != std::string::npos, "the vendor's line");
    check(pcr::device_fault_text(VK_NULL_HANDLE, says_nothing) == "the driver did not say why\n", "a refusal");
    check(pcr::device_fault_text(VK_NULL_HANDLE, nullptr).find("cannot") != std::string::npos, "no extension");
    std::printf("%d failures\n", failures);
    return failures != 0;
}
