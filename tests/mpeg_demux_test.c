/* The movie demultiplexer (port/sdk/libmpeg.c, sceMpegDemuxPssRing) over sectors the disc could not read: they are
   zeros (port/platform/disc.c), and the packets after them are still handed out and the bytes used, so the movie's
   reader is not given the same bytes again for ever. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libmpeg.h"
#include "port/movie_pace.h"
#include "port/platform.h"
#include "../port/sdk/mpeg2.h"

/* ---- what libmpeg.c and mpeg2.c call in the port, not reached by demultiplexing ---- */
void *ee_hw_ptr(uint32_t ee_address) {
    static uint32_t registers[64];

    (void)ee_address;
    return registers;
}

void port_event(const char *fmt, ...) {
    va_list args;

    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
}

void port_fatal(const char *file, int line, const char *fmt, ...) {
    va_list args;

    va_start(args, fmt);
    fprintf(stderr, "%s:%d: ", file, line);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    exit(2);
}

int port_ipu_read_qword(uint8_t qword[16]) {
    (void)qword;
    return 0;
}

void port_ipu_set_bp(int unused_bits) {
    (void)unused_bits;
}

void port_todo(const char *what, const char *file, int line) {
    fprintf(stderr, "%s:%d: todo: %s\n", file, line, what);
}

/* ---- the test ---- */
enum { SECTOR = 2048, PACK_HEADER = 14, PES_HEADER = 9, SLACK = 16 };

static int failures;

static void check(const char *name, int ok) {
    printf("%s: %s\n", ok ? "ok" : "FAILED", name);
    failures += !ok;
}

/* one sector: a pack, and in it one video packet (stream 0xE0) filling it, its payload `fill` */
static void write_pack(uint8_t *out, uint8_t fill) {
    static const uint8_t pack[PACK_HEADER] = {0x00, 0x00, 0x01, 0xBA, 0x44, 0x00, 0x04,
                                              0x00, 0x04, 0x01, 0x00, 0x00, 0x03, 0xF8};
    unsigned length = SECTOR - PACK_HEADER - 6;

    memcpy(out, pack, PACK_HEADER);
    out += PACK_HEADER;
    out[0] = 0x00;
    out[1] = 0x00;
    out[2] = 0x01;
    out[3] = 0xE0;
    out[4] = (uint8_t)(length >> 8);
    out[5] = (uint8_t)length;
    out[6] = 0x80; /* '10', not scrambled */
    out[7] = 0x00; /* no time stamps, no flags */
    out[8] = 0x00; /* no more header */
    memset(out + PES_HEADER, fill, SECTOR - PACK_HEADER - PES_HEADER);
}

typedef struct {
    int packets;
    uint8_t fills[8];
} Seen;

static int on_video(sceMpeg *mp, void *cbdata, void *any) {
    const sceMpegCbDataStr *record = cbdata;
    Seen *seen = any;

    (void)mp;
    if (seen->packets < (int)sizeof(seen->fills)) {
        seen->fills[seen->packets] = record->data[0];
    }
    seen->packets++;
    return 1;
}

/* the sectors described by `layout` ('p': a pack, '0': zeros) and `tail` more zero bytes, demultiplexed at once */
static int demux(const char *layout, int tail, Seen *seen) {
    size_t sectors = strlen(layout);
    int size = (int)(sectors * SECTOR) + tail;
    uint8_t *buf = calloc(1, (size_t)size + SLACK); /* (read a little past the end, as the movie's ring allows) */
    sceMpeg mp;
    size_t i;
    int consumed;

    for (i = 0; i < sectors; i++) {
        if (layout[i] == 'p') {
            write_pack(buf + i * SECTOR, (uint8_t)(0xA0 + i));
        }
    }
    memset(seen, 0, sizeof(*seen));
    sceMpegCreate(&mp, NULL, 0);
    sceMpegAddStrCallback(&mp, 0, 0, on_video, seen);
    consumed = sceMpegDemuxPssRing(&mp, buf, size, buf, -1);
    sceMpegDelete(&mp);
    free(buf);
    return consumed;
}

/* ---- a movie file's sound (port_mpeg_load_pcm) ---- */
enum { PCM_BYTES = 1024, PCM_HEADER = 40, FILE_SECTORS = 3 };

typedef struct {
    uint8_t bytes[FILE_SECTORS * SECTOR];
    uint32_t readable; /* sectors that can be read */
} SoundFile;

static int read_sound_file(void *context, uint32_t lsn, uint32_t sectors, void *buffer) {
    const SoundFile *file = context;

    if (lsn < 5 || lsn - 5 + sectors > file->readable) { /* (the file starts at sector 5) */
        return 0;
    }
    memcpy(buffer, file->bytes + (lsn - 5) * SECTOR, (size_t)sectors * SECTOR);
    return 1;
}

static void put_le32(uint8_t *out, uint32_t value) {
    for (int i = 0; i < 4; i++) {
        out[i] = (uint8_t)(value >> 8 * i);
    }
}

/* a private stream packet of `bytes` of the sound stream; its end */
static uint8_t *write_sound(uint8_t *out, const uint8_t *data, unsigned bytes) {
    static const uint8_t head[] = {0, 0, 1, 0xBD, 0, 0, 0x80, 0, 0, 0xFF, 0xA0, 0, 0};
    unsigned length = 3 + 4 + bytes;

    memcpy(out, head, sizeof(head));
    out[4] = (uint8_t)(length >> 8);
    out[5] = (uint8_t)length;
    memcpy(out + sizeof(head), data, bytes);
    return out + sizeof(head) + bytes;
}

static void test_sound(void) {
    static SoundFile file;
    uint8_t stream[PCM_HEADER + PCM_BYTES] = "SShd";
    uint32_t size = 0;
    uint8_t *end, *pcm;

    put_le32(stream + 4, 24);
    put_le32(stream + 8, 1);
    put_le32(stream + 12, 48000);
    put_le32(stream + 16, 2);
    put_le32(stream + 20, 512);
    memcpy(stream + 32, "SSbd", 4);
    put_le32(stream + 36, PCM_BYTES);
    for (int i = 0; i < PCM_BYTES; i++) {
        stream[PCM_HEADER + i] = (uint8_t)(i * 7);
    }
    write_pack(file.bytes, 0xA0);
    end = write_sound(file.bytes + SECTOR, stream, 30); /* (the sound's header split between packets) */
    write_sound(end, stream + 30, sizeof(stream) - 30);
    file.readable = FILE_SECTORS;

    pcm = port_mpeg_load_pcm(read_sound_file, &file, 5, sizeof(file.bytes), &size);
    check("a movie's sound: whole, from the reader given",
          pcm != NULL && size == PCM_BYTES && memcmp(pcm, stream + PCM_HEADER, PCM_BYTES) == 0);
    free(pcm);

    file.readable = 1;
    check("a file that cannot be read: no sound",
          port_mpeg_load_pcm(read_sound_file, &file, 5, sizeof(file.bytes), &size) == NULL);

    file.readable = FILE_SECTORS;
    end[13 + PCM_HEADER - 30 - 1] = 0x7F; /* (the sound's size, larger than the file) */
    check("a sound larger than its file: refused",
          port_mpeg_load_pcm(read_sound_file, &file, 5, sizeof(file.bytes), &size) == NULL);
}

/* ---- a movie's pictures a second ---- */
static void read_sequence(void *ctx, uint8_t qword[16]) {
    memcpy(qword, ctx, 16);
}

/* what the decoder reads from a 640x448 sequence header with this frame_rate_code */
static int rate_of(int code) {
    static Mpeg2Decoder d;
    uint8_t stream[16] = {0, 0, 1, 0xB3, 0x28, 0x01, 0xC0, 0x20, 0x00, 0x00, 0x20, 0x00, 0, 0, 1, 0xB7};
    int rate;

    stream[7] = (uint8_t)(0x20 | code);
    mpeg2_init(&d, read_sequence, stream);
    rate = mpeg2_next_picture(&d) == 0 && d.width == 640 && d.height == 448 ? d.pictures_per_second : -1;
    mpeg2_free(&d);
    return rate;
}

/* plays pictures as Movie_VblankHandler does; the vblank the last starts at, or -1 if one lasts fewer vblanks than least
   or more than most */
static int vblanks_of(uint32_t pictures, int per_second, int whole, uint32_t least, uint32_t most) {
    uint32_t shown = 0, last = 0;
    int half = 0;

    for (uint32_t vblank = 1;; vblank++) {
        int first_field = vblank % 2;

        if (half) {
            half = !movie_picture_ends(first_field, whole, per_second);
            shown += !half;
        } else if (movie_picture_starts(first_field, whole, vblank, shown, per_second)) {
            if (shown > 0 && (vblank - last < least || vblank - last > most)) {
                return -1;
            }
            last = vblank;
            half = 1;
            if (shown + 1 == pictures) {
                return (int)vblank;
            }
        }
    }
}

static void test_pace(void) {
    check("the European movies' rate", rate_of(3) == 25);
    check("the others' rate, 29.97 rounded", rate_of(4) == 30 && rate_of(5) == 30);
    check("a reserved rate: none", rate_of(15) == 0);
    /* (92.4 seconds are 5544 vblanks; the last picture starts two or three before) */
    check("the European opening's 2310 pictures: 92.4 seconds, two or three vblanks each",
          vblanks_of(2310, 25, 1, 2, 3) == 5542);
    check("as two fields: two or four each, as long", vblanks_of(2310, 25, 0, 2, 4) == 5543);
    check("the others' 2772: 92.4 seconds, two each",
          vblanks_of(2772, 30, 1, 2, 2) == 5543 && vblanks_of(2772, 30, 0, 2, 2) == 5543);
}

int main(void) {
    Seen seen;
    int consumed;

    test_pace();

    test_sound();

    consumed = demux("pp", 0, &seen);
    check("whole packs: both handed out, all used", consumed == 2 * SECTOR && seen.packets == 2);

    consumed = demux("p0p", 0, &seen);
    check("a zero sector between packs: the pack after it handed out, all used",
          consumed == 3 * SECTOR && seen.packets == 2 && seen.fills[0] == 0xA0 && seen.fills[1] == 0xA2);

    consumed = demux("0p", 0, &seen);
    check("a zero sector first: used, and the pack after it handed out", consumed == 2 * SECTOR && seen.packets == 1);

    consumed = demux("00", 0, &seen);
    check("only zeros: used but the last three bytes (they may begin a start code)",
          consumed == 2 * SECTOR - 3 && seen.packets == 0);

    consumed = demux("p", 2, &seen);
    check("two zero bytes after a pack: not used (they may begin a start code)",
          consumed == SECTOR && seen.packets == 1);

    return failures ? 1 : 0;
}
