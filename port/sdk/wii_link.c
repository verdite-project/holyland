/* The line to a Wii Remote on a USB adapter: port/include/port/wii_link.h */
#include "port/wii_link.h"

#ifdef KF4_HAVE_SDL
#include <SDL3/SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/wii_speaker.h"

#define NINTENDO 0x057E
#define WII_REMOTE 0x0306
#define ADAPTER_SLOTS 4
#define PATH_SIZE 256

#define READ_MS 20           /* for a report */
#define ANSWER_MS 200        /* a remote answers within this, or is not there */
#define SETTLE_MS 50         /* between the camera's settings, and after an attachment is switched */
#define LOOK_AGAIN_MS 500    /* between looks for a remote */
#define SILENT_ASK_S 0.5f    /* no reports for so long: is it still there? */
#define SILENT_GONE_S 1.5f
#define ATTACHED_AGREES 20   /* so many reports in turn say the Nunchuk came or went */
#define PART_KEPT_S 0.05f    /* the Nunchuk's and MotionPlus's reports come in turns: the last stands this long */

/* ---- What the threads share, under the lock ---------------------------------------------------- */
static struct {
    pthread_mutex_t lock;
    pthread_cond_t wake; /* a slot to look at, or stop */
    char slots[ADAPTER_SLOTS][PATH_SIZE]; /* "": none */
    WiiState state;      /* (its buttons as held) */
    uint32_t pressed;    /* since the last look */
    int c_pressed, z_pressed, swing_pressed, nunchuk_swing_pressed;
    WiiLinkSettings settings;
    int rumble;
    WiiSpeaker speaker;
    int speaker_on;
    int stop;
} shared = {.lock = PTHREAD_MUTEX_INITIALIZER, .wake = PTHREAD_COND_INITIALIZER,
            .settings = {.swing = WII_SWING_NORMAL, .bar = WII_BAR_BELOW}};
static pthread_t reader;
static int started;

static int stopping(void) {
    int stop;

    pthread_mutex_lock(&shared.lock);
    stop = shared.stop;
    pthread_mutex_unlock(&shared.lock);
    return stop;
}

/* ---- KF4_WII_SPEAKER_DUMP ----------------------------------------------------------------------- */
typedef struct {
    FILE *file;
    uint64_t from_ns;
    uint32_t samples;
    WiiAdpcm adpcm;
} SpeakerDump;

static void dump_header(SpeakerDump *d) {
    const uint32_t bytes = d->samples * 2;
    const struct {
        char riff[4];
        uint32_t size;
        char wave[8];
        uint32_t format_size;
        uint16_t format, channels;
        uint32_t rate, bytes_a_second;
        uint16_t frame_bytes, bits;
        char data[4];
        uint32_t data_size;
    } header = {{'R', 'I', 'F', 'F'}, 36 + bytes, {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}, 16, 1, 1, WII_SPEAKER_HZ,
                WII_SPEAKER_HZ * 2, 2, 16, {'d', 'a', 't', 'a'}, bytes};

    fwrite(&header, sizeof(header), 1, d->file);
}

static int dump_open(SpeakerDump *d) {
    const char *path = getenv("KF4_WII_SPEAKER_DUMP");

    *d = (SpeakerDump){.file = path != NULL ? fopen(path, "wb") : NULL, .from_ns = SDL_GetTicksNS()};
    if (d->file == NULL) {
        if (path != NULL) {
            fprintf(stderr, "[port] KF4_WII_SPEAKER_DUMP: cannot write %s\n", path);
        }
        return 0;
    }
    dump_header(d);
    return 1;
}

/* What a command does to the speaker; silence for the time since the last */
static void dump_command(SpeakerDump *d, const WiiCommand *command, uint64_t now_ns) {
    const uint64_t now = (now_ns - d->from_ns) * WII_SPEAKER_HZ / 1000000000;
    const int16_t silence = 0;
    int16_t samples[WII_SPEAKER_BYTES * 2];

    if (command->bytes[0] == 0x16) {
        d->adpcm = WII_ADPCM_START;
    }
    if (command->bytes[0] != 0x18) {
        return;
    }
    for (; d->samples < now; d->samples++) {
        fwrite(&silence, sizeof(silence), 1, d->file);
    }
    wii_adpcm_decode(&d->adpcm, command->bytes + 2, samples, WII_SPEAKER_BYTES);
    fwrite(samples, sizeof(samples), 1, d->file);
    d->samples += WII_SPEAKER_BYTES * 2;
}

static void dump_close(SpeakerDump *d) {
    fseek(d->file, 0, SEEK_SET);
    dump_header(d);
    fclose(d->file);
}

/* ---- The Wii Remote reader ---------------------------------------------------------------------- */
typedef struct {
    SDL_hid_device *device; /* NULL: a recording is played */
    WiiAttached attached;
    WiiCalibration calibration;
    WiiPointer pointer;
    WiiSwing swing, nunchuk_swing;
    WiiReading nunchuk, turning; /* the last report of each */
    float nunchuk_age_s, turning_age_s;
    uint64_t last_ns;
    int motor;
    int disagrees; /* reports in turn that say a Nunchuk came or went */
    FILE *record;
    uint64_t record_from_ns;
    SpeakerDump *dump; /* NULL: none wanted */
} Remote;

static int sent(Remote *r, WiiCommand command) {
    return SDL_hid_write(r->device, command.bytes, command.size) >= 0;
}

/* The next report, 0 after wait_ms without one, -1 when the adapter is gone */
static int receive(Remote *r, uint8_t report[WII_REPORT_SIZE], int wait_ms) {
    return SDL_hid_read_timeout(r->device, report, WII_REPORT_SIZE, wait_ms);
}

typedef int Wanted(const uint8_t *report, size_t size);

static int is_status(const uint8_t *report, size_t size) {
    return size > 0 && report[0] == WII_STATUS_REPORT;
}

static int is_memory(const uint8_t *report, size_t size) {
    return size > 0 && report[0] == WII_MEMORY_REPORT;
}

/* (a write's own: the camera's two settings are acknowledged too) */
static int is_write_done(const uint8_t *report, size_t size) {
    return wii_done(report, size, 0x16);
}

/* The report waited for, the others let go by; its size, 0 none */
static int answer(Remote *r, Wanted *wanted, uint8_t report[WII_REPORT_SIZE]) {
    const uint64_t until = SDL_GetTicks() + ANSWER_MS;

    while (SDL_GetTicks() < until && !stopping()) {
        const int size = receive(r, report, 20);

        if (size < 0) {
            return 0;
        }
        if (size > 0 && wanted(report, (size_t)size)) {
            return size;
        }
    }
    return 0;
}

static int write_register(Remote *r, uint32_t address, const uint8_t *data, size_t count) {
    uint8_t report[WII_REPORT_SIZE];

    return sent(r, wii_command_write(address, data, count, r->motor)) && answer(r, is_write_done, report) > 0;
}

static int write_byte(Remote *r, uint32_t address, uint8_t byte) {
    return write_register(r, address, &byte, 1);
}

/* `count` bytes, 16 at most; 0 when they did not come */
static int read_memory(Remote *r, WiiSpace space, uint32_t address, uint8_t *out, uint16_t count) {
    uint8_t report[WII_REPORT_SIZE];
    int size;

    if (!sent(r, wii_command_read(space, address, count, r->motor))) {
        return 0;
    }
    size = answer(r, is_memory, report);
    return size > 0 && wii_memory_read(report, (size_t)size, address, out, count) == count;
}

static WiiId read_id(Remote *r, uint32_t address) {
    uint8_t id[6];

    return read_memory(r, WII_REGISTERS, address, id, sizeof(id)) ? wii_id(id, sizeof(id)) : WII_ID_UNKNOWN;
}

/* Turns MotionPlus off, if it is on, and the Nunchuk behind it on: whether there is one */
static int start_nunchuk(Remote *r) {
    for (int attempt = 0; attempt < 3 && !stopping(); attempt++) {
        if (write_byte(r, 0xA400F0, 0x55)) {
            SDL_Delay(SETTLE_MS);
            write_byte(r, 0xA400FB, 0x00);
            if (read_id(r, 0xA400FA) == WII_ID_NUNCHUK) {
                return 1;
            }
        }
        SDL_Delay(SETTLE_MS);
    }
    return 0;
}

/* MotionPlus, with the Nunchuk's reports let through; 0: there is none */
static int start_motion_plus(Remote *r, int nunchuk) {
    if (read_id(r, 0xA600FA) != WII_ID_MOTION_PLUS || !write_byte(r, 0xA600F0, 0x55)) {
        return 0;
    }
    SDL_Delay(SETTLE_MS);
    if (!write_byte(r, 0xA600FE, nunchuk ? 0x05 : 0x04)) {
        return 0;
    }
    SDL_Delay(2 * SETTLE_MS); /* (it changes places with the Nunchuk) */
    return read_id(r, 0xA400FA) == WII_ID_MOTION_PLUS;
}

static void start_attached(Remote *r) {
    uint8_t memory[16];
    const int nunchuk = start_nunchuk(r);

    if (nunchuk && read_memory(r, WII_REGISTERS, 0xA40020, memory, sizeof(memory))) {
        wii_calibration_accelerometer(memory, sizeof(memory), &r->calibration.nunchuk);
        wii_calibration_stick(memory, sizeof(memory), &r->calibration);
    }
    if (start_motion_plus(r, nunchuk)) {
        r->attached = nunchuk ? WII_ATTACHED_MOTION_PLUS_NUNCHUK : WII_ATTACHED_MOTION_PLUS;
    } else if (nunchuk) {
        r->attached = start_nunchuk(r) ? WII_ATTACHED_NUNCHUK : WII_ATTACHED_NOTHING;
    } else {
        r->attached = WII_ATTACHED_NOTHING;
    }
}

/* The camera, as the Wii sets it up, at the third of its five sensitivities */
static int start_camera(Remote *r) {
    static const uint8_t sensitivity_1[9] = {0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0xAA, 0x00, 0x64};
    static const uint8_t sensitivity_2[2] = {0x63, 0x03};
    int ok = sent(r, wii_command_camera(0x13, r->motor));

    SDL_Delay(SETTLE_MS);
    ok = ok && sent(r, wii_command_camera(0x1A, r->motor));
    SDL_Delay(SETTLE_MS);
    ok = ok && write_byte(r, 0xB00030, 0x01);
    SDL_Delay(SETTLE_MS);
    ok = ok && write_register(r, 0xB00000, sensitivity_1, sizeof(sensitivity_1));
    SDL_Delay(SETTLE_MS);
    ok = ok && write_register(r, 0xB0001A, sensitivity_2, sizeof(sensitivity_2));
    SDL_Delay(SETTLE_MS);
    ok = ok && write_byte(r, 0xB00033, 0x01);
    SDL_Delay(SETTLE_MS);
    return ok && write_byte(r, 0xB00030, 0x08);
}

/* The speaker, muted and ready; 0: it would not, and the remote goes on without */
static int start_speaker(Remote *r) {
    uint8_t settings[WII_SPEAKER_SETTINGS_SIZE];

    wii_speaker_settings(WII_SPEAKER_HZ, settings);
    return sent(r, wii_command_speaker(1, r->motor)) && sent(r, wii_command_speaker_mute(1, r->motor)) &&
           write_byte(r, 0xA20009, 0x01) && write_register(r, WII_SPEAKER_SETTINGS, settings, sizeof(settings)) &&
           write_byte(r, 0xA20008, 0x01);
}

static void share_speaker(int on) {
    pthread_mutex_lock(&shared.lock);
    shared.speaker = (WiiSpeaker){0};
    shared.speaker_on = on;
    pthread_mutex_unlock(&shared.lock);
}

/* Sends the speaker what is due (a remote played from a recording has none: its dump only); 0: the remote went away */
static int follow_speaker(Remote *r) {
    for (;;) {
        const uint64_t now_ns = SDL_GetTicksNS();
        WiiCommand command;
        int due;

        pthread_mutex_lock(&shared.lock);
        due = shared.speaker_on && wii_speaker_next(&shared.speaker, now_ns, r->motor, &command);
        pthread_mutex_unlock(&shared.lock);
        if (!due) {
            return 1;
        }
        if (r->dump != NULL) {
            dump_command(r->dump, &command, now_ns);
        }
        if (r->device != NULL && !sent(r, command)) {
            return 0;
        }
    }
}

/* How long to wait for a report, READ_MS when the speaker wants nothing */
static int speaker_wait_ms(void) {
    int ms;

    pthread_mutex_lock(&shared.lock);
    ms = wii_speaker_wait_ms(&shared.speaker, SDL_GetTicksNS(), READ_MS);
    pthread_mutex_unlock(&shared.lock);
    return ms;
}

/* Everything asked of a remote that has answered; 0: it went away, or would not */
static int set_up(Remote *r) {
    uint8_t memory[10], drop[WII_REPORT_SIZE];

    r->calibration = wii_calibration_usual();
    if (!sent(r, wii_command_lights(1, r->motor))) {
        return 0;
    }
    if (read_memory(r, WII_MEMORY, 0x0016, memory, sizeof(memory))) {
        wii_calibration_accelerometer(memory, sizeof(memory), &r->calibration.accelerometer);
    }
    start_attached(r);
    if (!start_camera(r)) {
        return 0;
    }
    share_speaker(start_speaker(r));
    if (!wii_link_speaker_on()) {
        fprintf(stderr, "[port] Wii Remote: its speaker could not be set up\n");
    }
    while (receive(r, drop, 0) > 0) { /* (what came meanwhile, a change of what is attached among it) */
    }
    r->disagrees = 0;
    r->nunchuk_age_s = r->turning_age_s = PART_KEPT_S;
    r->last_ns = SDL_GetTicksNS();
    return sent(r, wii_command_send_data(r->motor));
}

static int has_nunchuk(WiiAttached attached) {
    return attached == WII_ATTACHED_NUNCHUK || attached == WII_ATTACHED_MOTION_PLUS_NUNCHUK;
}

static const char *attached_name(WiiAttached attached) {
    static const char *const names[] = {"nothing", "a Nunchuk", "MotionPlus", "MotionPlus and a Nunchuk"};

    return names[attached];
}

/* The Nunchuk's or MotionPlus's part of the reading from the last report that had it, as they take turns */
static void fill_in(Remote *r, WiiReading *reading, float elapsed_s) {
    r->nunchuk_age_s += elapsed_s;
    r->turning_age_s += elapsed_s;
    if (reading->has_nunchuk) {
        r->nunchuk = *reading;
        r->nunchuk_age_s = 0;
    } else if (r->nunchuk_age_s < PART_KEPT_S) {
        reading->has_nunchuk = 1;
        reading->stick_x = r->nunchuk.stick_x;
        reading->stick_y = r->nunchuk.stick_y;
        reading->c = r->nunchuk.c;
        reading->z = r->nunchuk.z;
        reading->nunchuk_acceleration_g = r->nunchuk.nunchuk_acceleration_g;
    }
    if (reading->has_turning) {
        r->turning = *reading;
        r->turning_age_s = 0;
    } else if (r->turning_age_s < PART_KEPT_S) {
        reading->has_turning = 1;
        reading->turning_deg_s = r->turning.turning_deg_s;
    }
}

/* Gives the main thread a reading */
static void share(const Remote *r, const WiiReading *reading, int swing, int nunchuk_swing) {
    WiiState now = {.connected = 1,
                    .nunchuk = has_nunchuk(r->attached),
                    .buttons = reading->buttons,
                    .c = reading->c,
                    .z = reading->z,
                    .swing = swing,
                    .nunchuk_swing = nunchuk_swing,
                    .stick_x = reading->stick_x,
                    .stick_y = reading->stick_y,
                    .pointer = r->pointer};

    pthread_mutex_lock(&shared.lock);
    shared.state = now;
    shared.pressed |= now.buttons;
    shared.c_pressed |= now.c;
    shared.z_pressed |= now.z;
    shared.swing_pressed |= now.swing;
    shared.nunchuk_swing_pressed |= now.nunchuk_swing;
    pthread_mutex_unlock(&shared.lock);
}

static void share_gone(void) {
    pthread_mutex_lock(&shared.lock);
    shared.state = (WiiState){0};
    shared.pressed = 0;
    shared.c_pressed = shared.z_pressed = shared.swing_pressed = shared.nunchuk_swing_pressed = 0;
    pthread_mutex_unlock(&shared.lock);
}

/* The Nunchuk's swing, forgotten while there is none */
static int nunchuk_swung(Remote *r, const WiiReading *reading, WiiSwingSensitivity sensitivity, float elapsed_s) {
    if (!reading->has_nunchuk) {
        r->nunchuk_swing = (WiiSwing){0};
        return 0;
    }
    return wii_swing_update(&r->nunchuk_swing, WII_SWUNG_NUNCHUK, sensitivity, reading->nunchuk_acceleration_g, NULL,
                            elapsed_s);
}

/* A data report, elapsed_s after the last */
static void take(Remote *r, const uint8_t *report, size_t size, float elapsed_s) {
    WiiReading reading;
    WiiLinkSettings settings;
    WiiVector turning;
    int swing, nunchuk_swing;

    if (!wii_report_read(report, size, r->attached, &r->calibration, &reading)) {
        return;
    }
    if (r->attached == WII_ATTACHED_MOTION_PLUS || r->attached == WII_ATTACHED_MOTION_PLUS_NUNCHUK) {
        r->disagrees = reading.nunchuk_connected != has_nunchuk(r->attached) ? r->disagrees + 1 : 0;
    }
    pthread_mutex_lock(&shared.lock);
    settings = shared.settings;
    pthread_mutex_unlock(&shared.lock);
    fill_in(r, &reading, elapsed_s);
    turning = wii_pointer_turning(&r->pointer, &reading);
    swing = wii_swing_update(&r->swing, WII_SWUNG_REMOTE, settings.swing, reading.acceleration_g,
                             reading.has_turning ? &turning : NULL, elapsed_s);
    nunchuk_swing = nunchuk_swung(r, &reading, settings.swing, elapsed_s);
    wii_pointer_update(&r->pointer, &reading, settings.bar, settings.remote_swings && wii_swing_moving(&r->swing),
                       elapsed_s);
    share(r, &reading, swing, nunchuk_swing);
}

/* The time since the last report. Several that waited together come at once: they are then a report's time apart. */
static float since_last_s(Remote *r) {
    const uint64_t now = SDL_GetTicksNS();
    const float elapsed_s = (float)(now - r->last_ns) / 1e9f;

    r->last_ns = now;
    return elapsed_s < 0.002f ? 0.002f : elapsed_s > 0.1f ? 0.1f : elapsed_s;
}

/* KF4_WII_RECORD's lines: "attached N", then "SECONDS BYTES" */
static void record_attached(Remote *r) {
    if (r->record != NULL) {
        fprintf(r->record, "attached %d\n", (int)r->attached);
    }
}

static void record_report(Remote *r, const uint8_t *report, size_t size) {
    if (r->record == NULL) {
        return;
    }
    fprintf(r->record, "%.4f ", (double)(SDL_GetTicksNS() - r->record_from_ns) / 1e9);
    for (size_t i = 0; i < size; i++) {
        fprintf(r->record, "%02x", report[i]);
    }
    fputc('\n', r->record);
}

/* The motor as the main thread last asked */
static int follow_rumble(Remote *r) {
    int asked;

    pthread_mutex_lock(&shared.lock);
    asked = shared.rumble;
    pthread_mutex_unlock(&shared.lock);
    if (asked == r->motor) {
        return 1;
    }
    r->motor = asked;
    return sent(r, wii_command_motor(asked));
}

/* Whether something was plugged in or out. MotionPlus, once on, says so itself of a Nunchuk in its reports; its own coming
   on is told of as an attachment too, which is no change. */
static int attached_changed(const Remote *r, const uint8_t *report, size_t size) {
    return r->disagrees >= ATTACHED_AGREES ||
           (report[0] == WII_STATUS_REPORT && wii_status_attached(report, size) != (r->attached != WII_ATTACHED_NOTHING));
}

/* Reads the remote until it goes away */
static void serve(Remote *r) {
    uint8_t report[WII_REPORT_SIZE];
    uint64_t heard_ns = SDL_GetTicksNS();
    int asked = 0;

    while (!stopping() && follow_rumble(r) && follow_speaker(r)) {
        const int size = receive(r, report, speaker_wait_ms());
        const float silent_s = (float)(SDL_GetTicksNS() - heard_ns) / 1e9f;

        if (size < 0 || (size == 0 && silent_s > SILENT_GONE_S)) {
            return;
        }
        if (size == 0) {
            if (silent_s > SILENT_ASK_S && !asked) {
                asked = 1;
                sent(r, wii_command_ask_status(r->motor));
            }
            continue;
        }
        heard_ns = SDL_GetTicksNS();
        asked = 0;
        record_report(r, report, (size_t)size);
        if (report[0] == WII_DATA_REPORT) {
            take(r, report, (size_t)size, since_last_s(r));
        }
        /* (after a status it waits to be told to send again) */
        if (report[0] == WII_STATUS_REPORT && !sent(r, wii_command_send_data(r->motor))) {
            return;
        }
        if (attached_changed(r, report, (size_t)size)) {
            if (!set_up(r)) {
                return;
            }
            heard_ns = SDL_GetTicksNS();
            fprintf(stderr, "[port] Wii Remote: with %s\n", attached_name(r->attached));
            record_attached(r);
        }
    }
}

/* A remote looked for on one of the adapter's slots, and read while it is there */
static void try_slot(const char *path, FILE *record, SpeakerDump *dump) {
    Remote r = {.record = record, .dump = dump, .record_from_ns = SDL_GetTicksNS()};
    uint8_t report[WII_REPORT_SIZE];

    r.device = SDL_hid_open_path(path);
    if (r.device == NULL) {
        static int said;

        if (!said) {
            said = 1;
            fprintf(stderr, "[port] Wii Remote adapter at %s: %s\n", path, SDL_GetError());
        }
        return;
    }
    if (!sent(&r, wii_command_ask_status(0)) || answer(&r, is_status, report) == 0) {
        SDL_hid_close(r.device); /* (no remote on this slot) */
        return;
    }
    if (!set_up(&r)) {
        fprintf(stderr, "[port] Wii Remote: answered, but could not be set up; trying again\n");
    } else {
        fprintf(stderr, "[port] Wii Remote: with %s\n", attached_name(r.attached));
        record_attached(&r);
        serve(&r);
        share_gone();
        fprintf(stderr, "[port] Wii Remote: gone\n");
        sent(&r, wii_command_motor(0));
    }
    share_speaker(0);
    sent(&r, wii_command_speaker(0, 0));
    SDL_hid_close(r.device);
}

static size_t bytes_of(const char *hex, uint8_t out[WII_REPORT_SIZE]) {
    const size_t pairs = strlen(hex) / 2;
    size_t n = 0;

    for (unsigned int v; n < WII_REPORT_SIZE && n < pairs && sscanf(hex + n * 2, "%2x", &v) == 1; n++) {
        out[n] = (uint8_t)v;
    }
    return n;
}

static void replay(const char *path, SpeakerDump *dump) {
    Remote r = {.dump = dump, .calibration = wii_calibration_usual(), .nunchuk_age_s = PART_KEPT_S, .turning_age_s = PART_KEPT_S};
    FILE *file = fopen(path, "r");
    const uint64_t from = SDL_GetTicksNS();
    double last = 0;
    char line[128], hex[64];

    if (file == NULL) {
        fprintf(stderr, "[port] KF4_WII_REPLAY: cannot open %s\n", path);
        return;
    }
    share_speaker(dump != NULL);
    while (fgets(line, sizeof(line), file) != NULL && !stopping()) {
        uint8_t report[WII_REPORT_SIZE];
        double at;
        int attached;

        if (sscanf(line, "attached %d", &attached) == 1) {
            r.attached = attached >= 0 && attached <= WII_ATTACHED_MOTION_PLUS_NUNCHUK ? (WiiAttached)attached
                                                                                      : WII_ATTACHED_NOTHING;
        } else if (sscanf(line, "%lf %63s", &at, hex) == 2) {
            const uint64_t at_ns = from + (uint64_t)((at > 0 ? at : 0) * 1e9);

            for (uint64_t now_ns; (now_ns = SDL_GetTicksNS()) < at_ns && !stopping();) {
                const uint64_t speaker_ns = (uint64_t)speaker_wait_ms() * 1000000 + 100000;

                SDL_DelayNS(speaker_ns < at_ns - now_ns ? speaker_ns : at_ns - now_ns);
                follow_speaker(&r);
            }
            take(&r, report, bytes_of(hex, report), at > last ? (float)(at - last) : 0.002f);
            last = at;
        }
    }
    fclose(file);
    share_speaker(0);
    share_gone();
}

static void *wii_remote_reader(void *unused) {
    const char *replayed = getenv("KF4_WII_REPLAY"), *recorded = getenv("KF4_WII_RECORD");
    FILE *record = recorded != NULL && replayed == NULL ? fopen(recorded, "w") : NULL;
    char slots[ADAPTER_SLOTS][PATH_SIZE];
    SpeakerDump dump_file, *dump = dump_open(&dump_file) ? &dump_file : NULL;

    (void)unused;
    if (recorded != NULL && replayed == NULL && record == NULL) {
        fprintf(stderr, "[port] KF4_WII_RECORD: cannot write %s\n", recorded);
    }
    if (replayed != NULL) {
        replay(replayed, dump);
        if (dump != NULL) {
            dump_close(dump);
        }
        return NULL;
    }
    while (!stopping()) {
        pthread_mutex_lock(&shared.lock);
        while (shared.slots[0][0] == '\0' && !shared.stop) {
            pthread_cond_wait(&shared.wake, &shared.lock);
        }
        memcpy(slots, shared.slots, sizeof(slots));
        pthread_mutex_unlock(&shared.lock);
        for (int i = 0; i < ADAPTER_SLOTS && slots[i][0] != '\0' && !stopping(); i++) {
            try_slot(slots[i], record, dump);
        }
        for (int waited = 0; waited < LOOK_AGAIN_MS && !stopping(); waited += SETTLE_MS) {
            SDL_Delay(SETTLE_MS);
        }
    }
    if (record != NULL) {
        fclose(record);
    }
    if (dump != NULL) {
        dump_close(dump);
    }
    return NULL;
}

/* ---- The main thread's side --------------------------------------------------------------------- */
static void stop_reader(void) {
    pthread_mutex_lock(&shared.lock);
    shared.stop = 1;
    pthread_cond_signal(&shared.wake);
    pthread_mutex_unlock(&shared.lock);
    pthread_join(reader, NULL);
}

void wii_link_start(void) {
    if (started || SDL_hid_init() != 0) {
        return;
    }
    started = pthread_create(&reader, NULL, wii_remote_reader, NULL) == 0;
    if (started) {
        atexit(stop_reader);
    } else {
        fprintf(stderr, "[port] Wii Remote: no thread to read it with\n");
    }
}

static void find_adapters(void) {
    char slots[ADAPTER_SLOTS][PATH_SIZE] = {{0}};
    SDL_hid_device_info *devices = SDL_hid_enumerate(NINTENDO, WII_REMOTE);
    int count = 0;

    for (const SDL_hid_device_info *d = devices; d != NULL && count < ADAPTER_SLOTS; d = d->next) {
        if (d->bus_type == SDL_HID_API_BUS_USB && strlen(d->path) < PATH_SIZE) {
            strcpy(slots[count++], d->path);
        }
    }
    SDL_hid_free_enumeration(devices);
    pthread_mutex_lock(&shared.lock);
    memcpy(shared.slots, slots, sizeof(slots));
    pthread_cond_signal(&shared.wake);
    pthread_mutex_unlock(&shared.lock);
}

/* (looking takes some milliseconds: only when something was plugged in or out, and once more a second later, as an
   adapter's parts come one after another) */
void wii_link_find(void) {
    static uint32_t seen_change;
    static uint64_t again_ms;
    static int looked;
    const uint32_t change = SDL_hid_device_change_count();
    const uint64_t now = SDL_GetTicks();

    if (!started) {
        return;
    }
    if (!looked || change != seen_change) {
        looked = 1;
        seen_change = change;
        again_ms = now + 1000;
        find_adapters();
    } else if (again_ms != 0 && now >= again_ms) {
        again_ms = 0;
        find_adapters();
    }
}

WiiState wii_link_look(void) {
    WiiState state;

    pthread_mutex_lock(&shared.lock);
    state = shared.state;
    state.buttons |= shared.pressed;
    state.c |= shared.c_pressed;
    state.z |= shared.z_pressed;
    state.swing |= shared.swing_pressed;
    state.nunchuk_swing |= shared.nunchuk_swing_pressed;
    shared.pressed = 0;
    shared.c_pressed = shared.z_pressed = shared.swing_pressed = shared.nunchuk_swing_pressed = 0;
    pthread_mutex_unlock(&shared.lock);
    return state;
}

void wii_link_set(WiiLinkSettings settings) {
    pthread_mutex_lock(&shared.lock);
    shared.settings = settings;
    pthread_mutex_unlock(&shared.lock);
}

void wii_link_rumble(int on) {
    pthread_mutex_lock(&shared.lock);
    shared.rumble = on != 0;
    pthread_mutex_unlock(&shared.lock);
}

int wii_link_pointer(WiiPlace *place) {
    int shown;

    pthread_mutex_lock(&shared.lock);
    shown = shared.state.pointer.shown;
    *place = shared.state.pointer.place;
    pthread_mutex_unlock(&shared.lock);
    return shown;
}

int wii_link_speaker_on(void) {
    int on;

    pthread_mutex_lock(&shared.lock);
    on = shared.speaker_on;
    pthread_mutex_unlock(&shared.lock);
    return on;
}

void wii_link_speak(const int16_t *samples, size_t count) {
    pthread_mutex_lock(&shared.lock);
    if (shared.speaker_on) {
        wii_speaker_put(&shared.speaker, samples, count, SDL_GetTicksNS());
    }
    pthread_mutex_unlock(&shared.lock);
}
#endif
