/* PC-only: see coop_file.h. */
#include "coop_file.h"

#include <stdlib.h>

#include "port/platform.h"

#define SECTOR_BYTES 2048u

uint8_t *CoopFile_Read(const char *name, size_t most, size_t *size) {
    uint32_t lsn, bytes, sectors;
    uint8_t *data;

    *size = 0;
    if (!port_disc_find_member(name, &lsn, &bytes) || bytes == 0 || bytes > most) {
        port_event("co-op: %s is not on the disc", name);
        return NULL;
    }
    sectors = (bytes + SECTOR_BYTES - 1) / SECTOR_BYTES;
    data = malloc((size_t)sectors * SECTOR_BYTES);
    if (data != NULL && !port_disc_read(lsn, sectors, data)) {
        port_event("co-op: %s could not be read", name);
        free(data);
        return NULL;
    }
    if (data != NULL) {
        *size = bytes;
    }
    return data;
}
