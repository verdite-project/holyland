/* coop_file.h: PC-only. A file of the disc's KF4.DAT read for co-op, outside the game's own loads and their buffers. The game's
   thread. */
#ifndef COOP_FILE_H
#define COOP_FILE_H

#include <stddef.h>
#include <stdint.h>

/* The member whole, for the caller to free; NULL: not there, or empty, or more than `most` bytes */
uint8_t *CoopFile_Read(const char *name, size_t most, size_t *size);

#endif
