/* GIF packets kept to be sent again (port/include/port/kept_packets.h): each a KeptPacket, then its bytes */
#include <stdlib.h>
#include <string.h>

#include "port/kept_packets.h"

_Static_assert(sizeof(KeptPacket) % 16 == 0, "the records and the qwords after them stay aligned");

static int make_room(KeptPackets *list, size_t bytes) {
    size_t needed = list->size + sizeof(KeptPacket) + bytes;
    uint8_t *grown;

    if (needed <= list->room) {
        return 1;
    }
    grown = realloc(list->data, needed * 2);
    if (grown == NULL) {
        return 0;
    }
    list->data = grown;
    list->room = needed * 2;
    return 1;
}

int kept_packets_add(KeptPackets *list, const KeptPacket *packet, const void *data) {
    KeptPacket kept = *packet;

    if (!make_room(list, kept.bytes)) {
        return 0;
    }
    memset(&kept.image, 0, sizeof(kept.image));
    memcpy(list->data + list->size, &kept, sizeof(kept));
    memcpy(list->data + list->size + sizeof(kept), data, kept.bytes);
    list->size += sizeof(kept) + kept.bytes;
    return 1;
}

int kept_packets_add_image(KeptPackets *list, const KeptPacket *packet) {
    KeptPacket kept = *packet;

    if (!make_room(list, 0)) {
        kept.image.let_go(kept.image.hold);
        return 0;
    }
    kept.bytes = (uint32_t)kept.image.size;
    memcpy(list->data + list->size, &kept, sizeof(kept));
    list->size += sizeof(kept);
    list->images++;
    return 1;
}

void kept_packets_clear(KeptPackets *list) {
    const KeptPacket *packet;
    uint8_t *bytes;
    size_t at = 0;

    while (list->images > 0 && (packet = kept_packets_next(list, &at, &bytes)) != NULL) {
        if (packet->image.bytes != NULL) {
            packet->image.let_go(packet->image.hold);
            list->images--;
        }
    }
    list->size = 0;
}

const KeptPacket *kept_packets_next(const KeptPackets *list, size_t *at, uint8_t **bytes) {
    const KeptPacket *packet;

    if (*at >= list->size) {
        return NULL;
    }
    packet = (const KeptPacket *)(const void *)(list->data + *at);
    *at += sizeof(*packet);
    *bytes = NULL;
    if (packet->image.bytes == NULL) {
        *bytes = list->data + *at;
        *at += packet->bytes;
    }
    return packet;
}
