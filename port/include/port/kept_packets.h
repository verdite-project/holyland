/* A list of the GIF packets sent to the GS, kept to be read and sent again: the frame's for the pictures between
   (port/platform/frame_interp.c), a vblank's for the fields' other half (field_frames.c). Each packet's bytes are
   copied, but for a texture's data that something else holds unchanged (known_uploads.h's blocks): that is only
   pointed to and held. Most of a frame's bytes are textures, and nothing that reads the packets again reads those.

   One thread: the DMA controller's. */
#ifndef PORT_KEPT_PACKETS_H
#define PORT_KEPT_PACKETS_H

#include <stddef.h>
#include <stdint.h>

/* The data after an IMAGE tag, whole, that stays as it is until let_go(hold) */
typedef struct {
    const void *bytes;
    size_t size;
    void *hold;
    void (*let_go)(void *hold);
} PortHeldImage;

typedef struct {
    uint32_t path;    /* the GIF path */
    uint32_t bytes;   /* the packet's */
    uint32_t what;    /* the keeper's own notes on it: these four */
    uint32_t serial;
    uint32_t program;
    uint64_t key;
    PortHeldImage image; /* image.bytes not NULL: all of the packet is this image's data */
} KeptPacket;

/* All zero: an empty list */
typedef struct {
    uint8_t *data;
    size_t size, room; /* (size 0: no packets) */
    size_t images;
} KeptPackets;

/* packet->bytes bytes at data (whole qwords) added. 0: out of memory, not added */
int kept_packets_add(KeptPackets *list, const KeptPacket *packet, const void *data);
/* The image packet->image names added, now the list's to let go. 0: out of memory, not added (let go) */
int kept_packets_add_image(KeptPackets *list, const KeptPacket *packet);
/* Every packet taken out, the images let go; the room stays */
void kept_packets_clear(KeptPackets *list);
/* The packet at *at (0 the first), its bytes (NULL for an image) and *at the next's; NULL past the last */
const KeptPacket *kept_packets_next(const KeptPackets *list, size_t *at, uint8_t **bytes);

#endif
