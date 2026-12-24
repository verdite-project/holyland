/* GIF packets kept to be sent again (port/platform/kept_packets.c): each read back in order as it was added, an image
   by the bytes held and not a copy, and every image let go once: at a clear, or at once when it cannot be kept.
   Run it under ASan and UBSan. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/kept_packets.h"

static int failures;
static int held;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                     \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

static void let_go(void *hold) {
    ++*(int *)hold;
    held--;
}

int main(void) {
    static uint8_t texture[4096], packet_bytes[160];
    static int times_let_go[100];
    KeptPackets list = {0}, other;
    const KeptPacket *packet;
    uint8_t *bytes;
    size_t at, i;
    int round, n;

    for (i = 0; i < sizeof(packet_bytes); i++) {
        packet_bytes[i] = (uint8_t)(i * 7);
    }
    for (round = 0; round < 3; round++) {
        memset(times_let_go, 0, sizeof(times_let_go));
        for (n = 0; n < 200; n++) {
            KeptPacket kept = {.path = (uint32_t)(n % 4), .key = (uint64_t)n << 40, .serial = (uint32_t)n};

            if (n % 2) {
                kept.image = (PortHeldImage){texture + n * 16, (size_t)(n % 7 + 1) * 16, &times_let_go[n / 2], let_go};
                held++;
                CHECK(kept_packets_add_image(&list, &kept));
            } else {
                kept.bytes = (uint32_t)(n % 11) * 16;
                CHECK(kept_packets_add(&list, &kept, packet_bytes));
            }
        }
        other = list; /* (the lists change hands by assignment: frame_interp.c's pending frame) */
        for (at = 0, n = 0; (packet = kept_packets_next(&other, &at, &bytes)) != NULL; n++) {
            CHECK(packet->path == (uint32_t)(n % 4) && packet->serial == (uint32_t)n && packet->key == (uint64_t)n << 40);
            if (n % 2) {
                CHECK(bytes == NULL && packet->image.bytes == texture + n * 16);
                CHECK(packet->bytes == (uint32_t)(n % 7 + 1) * 16);
            } else {
                CHECK(bytes != NULL && packet->bytes == (uint32_t)(n % 11) * 16);
                CHECK(memcmp(bytes, packet_bytes, packet->bytes) == 0);
            }
        }
        CHECK(n == 200 && held == 100);
        list = other;
        kept_packets_clear(&list);
        CHECK(held == 0 && list.size == 0 && list.images == 0);
        for (n = 0; n < 100; n++) {
            CHECK(times_let_go[n] == 1);
        }
        at = 0;
        CHECK(kept_packets_next(&list, &at, &bytes) == NULL);
    }
    free(list.data);
    printf("kept packets: %s\n", failures ? "FAILED" : "all passed");
    return failures != 0;
}
