/* The Wii Remote's reports and commands: port/include/port/wii_protocol.h */
#include <string.h>

#include "port/wii_protocol.h"

#define ATTACHED_AT 16 /* the last six bytes of a data report */
#define LIGHTS_AT 6

/* MotionPlus: units a degree a second when it turns slowly, and how much coarser when fast */
#define TURN_UNITS 13.768f
#define TURN_FAST (2000.0f / 440.0f)
#define TURN_REST 8063.0f

WiiCalibration wii_calibration_usual(void) {
    const WiiCalibration usual = {
        .accelerometer = {.zero = {512, 512, 512}, .one_g = {612, 612, 612}},
        .nunchuk = {.zero = {512, 512, 512}, .one_g = {716, 716, 716}},
        .stick = {35, 128, 228, 27, 128, 220},
    };
    return usual;
}

int wii_calibration_accelerometer(const uint8_t *bytes, size_t size, WiiAccelerometer *out) {
    WiiAccelerometer read;

    if (size < 8) {
        return 0;
    }
    read.zero.x = (float)(bytes[0] << 2 | (bytes[3] >> 4 & 3));
    read.zero.y = (float)(bytes[1] << 2 | (bytes[3] >> 2 & 3));
    read.zero.z = (float)(bytes[2] << 2 | (bytes[3] & 3));
    read.one_g.x = (float)(bytes[4] << 2 | (bytes[7] >> 4 & 3));
    read.one_g.y = (float)(bytes[5] << 2 | (bytes[7] >> 2 & 3));
    read.one_g.z = (float)(bytes[6] << 2 | (bytes[7] & 3));
    /* (1 g is about 100 units, 200 in a Nunchuk; an empty or copied memory has anything) */
    if (read.one_g.x - read.zero.x < 50 || read.one_g.y - read.zero.y < 50 || read.one_g.z - read.zero.z < 50) {
        return 0;
    }
    *out = read;
    return 1;
}

int wii_calibration_stick(const uint8_t *bytes, size_t size, WiiCalibration *out) {
    WiiStick read;

    if (size < 14) {
        return 0;
    }
    read = (WiiStick){.high_x = bytes[8], .low_x = bytes[9], .centre_x = bytes[10],
                      .high_y = bytes[11], .low_y = bytes[12], .centre_y = bytes[13]};
    if (read.high_x < read.centre_x + 40 || read.centre_x < read.low_x + 40 || read.high_y < read.centre_y + 40 ||
        read.centre_y < read.low_y + 40) {
        return 0;
    }
    out->stick = read;
    return 1;
}

static WiiVector in_g(int x, int y, int z, const WiiAccelerometer *a) {
    const WiiVector v = {((float)x - a->zero.x) / (a->one_g.x - a->zero.x),
                         ((float)y - a->zero.y) / (a->one_g.y - a->zero.y),
                         ((float)z - a->zero.z) / (a->one_g.z - a->zero.z)};

    return v;
}

/* -1 to 1 */
static float stick_axis(int raw, int low, int centre, int high) {
    const float way = raw < centre ? (float)(raw - centre) / (float)(centre - low)
                                   : (float)(raw - centre) / (float)(high - centre);

    return way < -1.0f ? -1.0f : way > 1.0f ? 1.0f : way;
}

static WiiLight light(int x, int y) {
    const WiiLight seen = {1, x, y}, none = {0, 0, 0};

    return y < 768 ? seen : none; /* (none: every bit set) */
}

/* The camera's basic mode: two lights in each five bytes */
static void read_lights(const uint8_t *bytes, WiiLight out[WII_LIGHTS]) {
    for (int pair = 0; pair < WII_LIGHTS / 2; pair++) {
        const uint8_t *b = bytes + pair * 5;

        out[pair * 2] = light(b[0] | (b[2] & 0x30) << 4, b[1] | (b[2] & 0xC0) << 2);
        out[pair * 2 + 1] = light(b[3] | (b[2] & 0x03) << 8, b[4] | (b[2] & 0x0C) << 6);
    }
}

static void read_stick(const uint8_t *b, const WiiStick *stick, WiiReading *out) {
    out->stick_x = stick_axis(b[0], stick->low_x, stick->centre_x, stick->high_x);
    out->stick_y = stick_axis(b[1], stick->low_y, stick->centre_y, stick->high_y);
}

static void read_nunchuk(const uint8_t *b, const WiiCalibration *calibration, WiiReading *out) {
    out->has_nunchuk = 1;
    read_stick(b, &calibration->stick, out);
    out->nunchuk_acceleration_g = in_g(b[2] << 2 | (b[5] >> 2 & 3), b[3] << 2 | (b[5] >> 4 & 3),
                                       b[4] << 2 | (b[5] >> 6 & 3), &calibration->nunchuk);
    out->c = !(b[5] & 2);
    out->z = !(b[5] & 1);
}

/* MotionPlus passes the Nunchuk's on with the accelerometer's lowest bits dropped, to have room for its own */
static void read_nunchuk_passed_on(const uint8_t *b, const WiiCalibration *calibration, WiiReading *out) {
    out->has_nunchuk = 1;
    read_stick(b, &calibration->stick, out);
    out->nunchuk_acceleration_g = in_g(b[2] << 2 | (b[5] >> 3 & 2), b[3] << 2 | (b[5] >> 4 & 2),
                                       (b[4] & 0xFE) << 2 | (b[5] >> 5 & 6), &calibration->nunchuk);
    out->c = !(b[5] & 8);
    out->z = !(b[5] & 4);
}

static float turning(int low, int high, int slow) {
    const float units = (float)(low | (high & 0xFC) << 6) - TURN_REST;

    return units / TURN_UNITS * (slow ? 1.0f : TURN_FAST);
}

static void read_motion_plus(const uint8_t *b, WiiReading *out) {
    out->has_turning = 1;
    out->turning_deg_s.z = turning(b[0], b[3], b[3] & 2);
    out->turning_deg_s.y = turning(b[1], b[4], b[4] & 2);
    out->turning_deg_s.x = turning(b[2], b[5], b[3] & 1);
    out->nunchuk_connected = b[4] & 1;
}

static void read_attached(const uint8_t *b, WiiAttached attached, const WiiCalibration *calibration, WiiReading *out) {
    switch (attached) {
    case WII_ATTACHED_NOTHING:
        return;
    case WII_ATTACHED_NUNCHUK:
        read_nunchuk(b, calibration, out);
        return;
    case WII_ATTACHED_MOTION_PLUS:
    case WII_ATTACHED_MOTION_PLUS_NUNCHUK:
        if (b[5] & 2) { /* (which of the two this report brings) */
            read_motion_plus(b, out);
        } else if (attached == WII_ATTACHED_MOTION_PLUS_NUNCHUK) {
            read_nunchuk_passed_on(b, calibration, out);
            out->nunchuk_connected = b[4] & 1;
        }
        return;
    }
}

int wii_report_read(const uint8_t *report, size_t size, WiiAttached attached, const WiiCalibration *calibration,
                    WiiReading *out) {
    if (size < WII_REPORT_SIZE || report[0] != WII_DATA_REPORT) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    out->buttons = (uint32_t)(report[1] & 0x1F) | (uint32_t)(report[2] & 0x9F) << 8;
    out->acceleration_g = in_g(report[3] << 2 | (report[1] >> 5 & 3), report[4] << 2 | (report[2] >> 4 & 2),
                               report[5] << 2 | (report[2] >> 5 & 2), &calibration->accelerometer);
    read_lights(report + LIGHTS_AT, out->lights);
    read_attached(report + ATTACHED_AT, attached, calibration, out);
    return 1;
}

static WiiCommand command(uint8_t id, size_t size, int flags, int motor) {
    WiiCommand c = {{id, (uint8_t)(flags | (motor != 0))}, size};

    return c;
}

WiiCommand wii_command_lights(int player_light, int motor) {
    return command(0x11, 2, player_light >= 1 && player_light <= 4 ? 0x08 << player_light : 0, motor);
}

WiiCommand wii_command_motor(int motor) {
    return command(0x10, 2, 0, motor);
}

WiiCommand wii_command_ask_status(int motor) {
    return command(0x15, 2, 0, motor);
}

WiiCommand wii_command_send_data(int motor) {
    WiiCommand c = command(0x12, 3, 0x04, motor);

    c.bytes[2] = WII_DATA_REPORT;
    return c;
}

WiiCommand wii_command_camera(uint8_t report, int motor) {
    return command(report, 2, 0x06, motor); /* (on, and say when it is done) */
}

static void put_address(WiiCommand *c, uint32_t address) {
    c->bytes[2] = (uint8_t)(address >> 16);
    c->bytes[3] = (uint8_t)(address >> 8);
    c->bytes[4] = (uint8_t)address;
}

WiiCommand wii_command_read(WiiSpace space, uint32_t address, uint16_t count, int motor) {
    WiiCommand c = command(0x17, 7, space == WII_REGISTERS ? 0x04 : 0, motor);

    put_address(&c, address);
    c.bytes[5] = (uint8_t)(count >> 8);
    c.bytes[6] = (uint8_t)count;
    return c;
}

WiiCommand wii_command_write(uint32_t address, const uint8_t *data, size_t count, int motor) {
    WiiCommand c = command(0x16, WII_REPORT_SIZE, 0x04, motor);

    count = count > 16 ? 16 : count;
    put_address(&c, address);
    c.bytes[5] = (uint8_t)count;
    memcpy(c.bytes + 6, data, count);
    return c;
}

WiiCommand wii_command_speaker(int on, int motor) {
    return command(0x14, 2, on ? 0x04 : 0, motor);
}

WiiCommand wii_command_speaker_mute(int muted, int motor) {
    return command(0x19, 2, muted ? 0x04 : 0, motor);
}

WiiCommand wii_command_speaker_restart(int motor) {
    const uint8_t clear = 0x0E; /* (as the Wii's games write it) */

    return wii_command_write(0xA20007, &clear, 1, motor);
}

WiiCommand wii_command_sound(const uint8_t *adpcm, size_t count, int motor) {
    WiiCommand c = command(0x18, WII_REPORT_SIZE, 0, motor);

    count = count > WII_SPEAKER_BYTES ? WII_SPEAKER_BYTES : count;
    c.bytes[1] = (uint8_t)(count << 3 | (motor != 0));
    memcpy(c.bytes + 2, adpcm, count);
    return c;
}

void wii_speaker_settings(int hz, uint8_t out[WII_SPEAKER_SETTINGS_SIZE]) {
    const int divisor = 12000000 / hz;
    const uint8_t settings[WII_SPEAKER_SETTINGS_SIZE] = {
        0x00, 0x00 /* ADPCM */, (uint8_t)divisor, (uint8_t)(divisor >> 8), 0x7F /* the loudest games go */, 0x0C, 0x0E};

    memcpy(out, settings, sizeof(settings));
}

int wii_memory_read(const uint8_t *report, size_t size, uint32_t address, uint8_t *out, size_t max) {
    size_t count;

    if (size < WII_REPORT_SIZE || report[0] != WII_MEMORY_REPORT || (report[3] & 0x0F) != 0 ||
        (uint32_t)(report[4] << 8 | report[5]) != (address & 0xFFFF)) {
        return -1;
    }
    count = (size_t)(report[3] >> 4) + 1;
    count = count > max ? max : count;
    memcpy(out, report + 6, count);
    return (int)count;
}

int wii_status_attached(const uint8_t *report, size_t size) {
    return size >= 4 && report[0] == WII_STATUS_REPORT && (report[3] & 0x02) != 0;
}

int wii_done(const uint8_t *report, size_t size, uint8_t command_id) {
    return size >= 5 && report[0] == WII_DONE_REPORT && report[3] == command_id && report[4] == 0;
}

WiiId wii_id(const uint8_t *id, size_t size) {
    if (size < 6 || (id[2] != 0xA4 && id[2] != 0xA6) || id[3] != 0x20) {
        return WII_ID_UNKNOWN;
    }
    if (id[4] == 0x00 && id[5] == 0x00) {
        return WII_ID_NUNCHUK;
    }
    return id[5] == 0x05 ? WII_ID_MOTION_PLUS : WII_ID_UNKNOWN;
}
