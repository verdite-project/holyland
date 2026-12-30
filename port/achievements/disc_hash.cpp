#include "disc_hash.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

extern "C" {
#include "port/platform.h"
#include "util/md5.h"
}

namespace port::achievements {

std::string played_disc_hash() {
    constexpr std::uint32_t kSectorsARead = 64;
    const std::string boot = port_disc_info()->boot;
    std::uint32_t lsn = 0, size = 0;
    if (boot.empty() || !port_disc_find(("\\" + boot).c_str(), &lsn, &size))
        return {};
    md5_state_t md5;
    md5_init(&md5);
    md5_append(&md5, reinterpret_cast<const md5_byte_t *>(boot.data()), int(boot.size()));
    std::vector<md5_byte_t> buffer(kSectorsARead * DISC_SECTOR_SIZE);
    for (std::uint32_t left = size; left > 0;) {
        const std::uint32_t bytes = std::min<std::uint32_t>(left, std::uint32_t(buffer.size()));
        const std::uint32_t sectors = (bytes + DISC_SECTOR_SIZE - 1) / DISC_SECTOR_SIZE;
        if (!port_disc_read(lsn, sectors, buffer.data()))
            return {};
        md5_append(&md5, buffer.data(), int(bytes));
        lsn += sectors;
        left -= bytes;
    }
    md5_byte_t digest[16];
    md5_finish(&md5, digest);
    std::string hex(32, '0');
    for (std::size_t i = 0; i < 16; i++)
        std::snprintf(&hex[i * 2], 3, "%02x", digest[i]);
    return hex;
}

} // namespace port::achievements
