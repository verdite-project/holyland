/* port/sdk/wii_protocol.c: a Wii Remote's reports read and its commands made. The captures are a remote's with MotionPlus
   inside and a Nunchuk, lying on its back's side on a table, through a DolphinBar (2026-12-31).

     wii_protocol_test */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "port/wii_protocol.h"

static int failed, checked;

static void check(const char *what, int ok) {
    checked++;
    failed += !ok;
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

static size_t bytes_of(const char *hex, uint8_t out[WII_REPORT_SIZE]) {
    size_t n = 0;

    for (unsigned int v; n < WII_REPORT_SIZE && sscanf(hex + n * 2, "%2x", &v) == 1; n++) {
        out[n] = (uint8_t)v;
    }
    return n;
}

static int near(float a, float b, float within) {
    return fabsf(a - b) <= within;
}

static WiiReading read_hex(const char *hex, WiiAttached attached) {
    const WiiCalibration usual = wii_calibration_usual();
    uint8_t report[WII_REPORT_SIZE];
    WiiReading reading;

    memset(&reading, 0xEE, sizeof(reading));
    check("the report is read", wii_report_read(report, bytes_of(hex, report), attached, &usual, &reading));
    return reading;
}

static void captured(void) {
    WiiReading r = read_hex("372040818199fffffffffffffffffffffe142e7f8382", WII_ATTACHED_MOTION_PLUS_NUNCHUK);

    check("nothing pressed", r.buttons == 0);
    check("gravity is up, a g", near(r.acceleration_g.z, 1, 0.1f) && near(r.acceleration_g.x, 0, 0.1f) &&
                                    near(r.acceleration_g.y, 0, 0.1f));
    check("no lights", !r.lights[0].seen && !r.lights[1].seen && !r.lights[2].seen && !r.lights[3].seen);
    check("MotionPlus's turn", r.has_turning && !r.has_nunchuk);
    check("is next to none, lying still", near(r.turning_deg_s.x, 0, 15) && near(r.turning_deg_s.y, 0, 15) &&
                                              near(r.turning_deg_s.z, 0, 15));
    check("and it says the Nunchuk is there", r.nunchuk_connected);

    r = read_hex("372040818199ffffffffffffffffffff7d81746061dc", WII_ATTACHED_MOTION_PLUS_NUNCHUK);
    check("the next is the Nunchuk's", r.has_nunchuk && !r.has_turning && r.nunchuk_connected);
    check("its stick at rest", near(r.stick_x, 0, 0.06f) && near(r.stick_y, 0, 0.06f));
    check("C and Z up", !r.c && !r.z);
    check("gravity in the Nunchuk, a g", near(hypotf(hypotf(r.nunchuk_acceleration_g.x, r.nunchuk_acceleration_g.y),
                                                     r.nunchuk_acceleration_g.z), 1, 0.15f));
    r = read_hex("372040818199ffffffffffffffffffff7d81746061d4", WII_ATTACHED_MOTION_PLUS_NUNCHUK);
    check("C down", r.c && !r.z);
    r = read_hex("372040818199ffffffffffffffffffff7d81746061d8", WII_ATTACHED_MOTION_PLUS_NUNCHUK);
    check("Z down", !r.c && r.z);
}

static void buttons_and_lights(void) {
    WiiReading r = read_hex("371f9f808080000000000000000000008080808080ff", WII_ATTACHED_NOTHING);

    check("every button",
          r.buttons == (WII_BUTTON_LEFT | WII_BUTTON_RIGHT | WII_BUTTON_DOWN | WII_BUTTON_UP | WII_BUTTON_PLUS |
                        WII_BUTTON_TWO | WII_BUTTON_ONE | WII_BUTTON_B | WII_BUTTON_A | WII_BUTTON_MINUS |
                        WII_BUTTON_HOME));
    check("nothing attached, nothing read", !r.has_nunchuk && !r.has_turning);
    r = read_hex("376000808080000000000000000000008080808080ff", WII_ATTACHED_NOTHING);
    check("the acceleration's low bits are no buttons", r.buttons == 0);
    /* lights at (0x123, 0x045) and (0x2AB, 0x1CD), then (0x3FF, 0x2FF) and none */
    r = read_hex("37000080808023451" "6" "abcdffffbffffff" "8080808080ff", WII_ATTACHED_NOTHING);
    check("the first light", r.lights[0].seen && r.lights[0].x == 0x123 && r.lights[0].y == 0x045);
    check("the second", r.lights[1].seen && r.lights[1].x == 0x2AB && r.lights[1].y == 0x1CD);
    check("the corner", r.lights[2].seen && r.lights[2].x == 0x3FF && r.lights[2].y == 0x2FF);
    check("and no fourth", !r.lights[3].seen);
}

static void nunchuk_alone(void) {
    WiiReading r = read_hex("37000080809affffffffffffffffffffe41b80808002", WII_ATTACHED_NUNCHUK);

    check("the stick hard right and down", near(r.stick_x, 1, 0.01f) && near(r.stick_y, -1, 0.01f));
    check("Z down, C up", r.z && !r.c);
    check("nothing pulls at it", near(r.nunchuk_acceleration_g.x, 0, 0.01f) &&
                                     near(r.nunchuk_acceleration_g.y, 0, 0.01f) &&
                                     near(r.nunchuk_acceleration_g.z, 0, 0.01f));
    r = read_hex("37000080809affffffffffffffffffff8080b380b303", WII_ATTACHED_NUNCHUK);
    check("a g to the left and a g up", near(r.nunchuk_acceleration_g.x, 1, 0.01f) &&
                                            near(r.nunchuk_acceleration_g.y, 0, 0.01f) &&
                                            near(r.nunchuk_acceleration_g.z, 1, 0.01f));
}

static void nonsense(void) {
    const WiiCalibration usual = wii_calibration_usual();
    WiiCalibration c = usual;
    uint8_t report[WII_REPORT_SIZE] = {0x37}, out[16];
    WiiReading reading;

    for (size_t size = 0; size < WII_REPORT_SIZE; size++) {
        uint8_t exact[WII_REPORT_SIZE]; /* (ASan: nothing past `size` is read) */

        memcpy(exact, report, sizeof(exact));
        if (wii_report_read(exact, size, WII_ATTACHED_NUNCHUK, &usual, &reading)) {
            check("a short report is refused", 0);
        }
    }
    report[0] = 0x30;
    check("another report is refused", !wii_report_read(report, sizeof(report), WII_ATTACHED_NOTHING, &usual, &reading));
    memset(report, 0xFF, sizeof(report));
    check("an empty memory is no calibration", !wii_calibration_accelerometer(report, 10, &c.accelerometer) &&
                                                   !wii_calibration_stick(report, 16, &c));
    check("and changes nothing", memcmp(&c, &usual, sizeof(c)) == 0);
    bytes_of("210000f70016808080159999990e00c3808080159999", report);
    check("a read that failed", wii_memory_read(report, sizeof(report), 0x16, out, sizeof(out)) == -1);
}

static void memory(void) {
    WiiCalibration c = wii_calibration_usual();
    uint8_t report[WII_REPORT_SIZE], out[16] = {0};

    bytes_of("210000f00016808080159999990e00c3808080159999", report);
    check("16 bytes", wii_memory_read(report, sizeof(report), 0x16, out, sizeof(out)) == 16 && out[0] == 0x80);
    check("no more than asked", wii_memory_read(report, sizeof(report), 0x16, out, 10) == 10);
    check("another address is another's", wii_memory_read(report, sizeof(report), 0x20, out, sizeof(out)) == -1);
    check("the remote's own calibration", wii_calibration_accelerometer(out, sizeof(out), &c.accelerometer));
    check("as it says", c.accelerometer.zero.x == 513 && c.accelerometer.one_g.x == 612 && c.accelerometer.one_g.y == 615);
    bytes_of("2100005000fa0100a420000500000000000000000000", report);
    wii_memory_read(report, sizeof(report), 0xA600FA, out, 6);
    check("MotionPlus's id", wii_id(out, 6) == WII_ID_MOTION_PLUS);
    bytes_of("2100005000faff00a420000000000000000000000000", report);
    wii_memory_read(report, sizeof(report), 0xA400FA, out, 6);
    check("the Nunchuk's", wii_id(out, 6) == WII_ID_NUNCHUK);
    check("another thing's", wii_id((const uint8_t[]){0, 0, 0xA4, 0x20, 1, 1}, 6) == WII_ID_UNKNOWN);
    bytes_of("2200001600", report);
    /* (captured: lights, camera and something attached; and with nothing) */
    static const uint8_t with[] = {0x20, 0, 0, 0x1A, 0, 0, 0x9E}, without[] = {0x20, 0, 0, 0x18, 0, 0, 0x9E};
    check("a status tells of an attachment", wii_status_attached(with, 7) && !wii_status_attached(without, 7) &&
                                                 !wii_status_attached(with, 3));
    check("a write done", wii_done(report, 5, 0x16) && !wii_done(report, 5, 0x12) && !wii_done(report, 4, 0x16));
}

static void commands(void) {
    WiiCommand c = wii_command_write(0xB00030, (const uint8_t[]){8}, 1, 0);

    check("a write", c.size == 22 && memcmp(c.bytes, (const uint8_t[]){0x16, 4, 0xB0, 0, 0x30, 1, 8, 0}, 8) == 0);
    c = wii_command_read(WII_MEMORY, 0x16, 10, 1);
    check("a read, the motor kept on", c.size == 7 && memcmp(c.bytes, (const uint8_t[]){0x17, 1, 0, 0, 0x16, 0, 10}, 7) == 0);
    c = wii_command_lights(1, 0);
    check("the first light", c.size == 2 && c.bytes[0] == 0x11 && c.bytes[1] == 0x10);
    c = wii_command_send_data(0);
    {
        uint8_t settings[WII_SPEAKER_SETTINGS_SIZE];
        WiiCommand s = wii_command_sound((const uint8_t[]){1, 2, 3}, 3, 1);

        check("sound: how much of it above the motor", s.size == 22 && memcmp(s.bytes, (const uint8_t[]){0x18, 0x19, 1, 2, 3, 0}, 6) == 0);
        s = wii_command_speaker(1, 0);
        check("the speaker on", s.size == 2 && s.bytes[0] == 0x14 && s.bytes[1] == 4);
        s = wii_command_speaker_mute(0, 1);
        check("not muted, the motor kept on", s.size == 2 && s.bytes[0] == 0x19 && s.bytes[1] == 1);
        s = wii_command_speaker_restart(0);
        check("its decoder restarted", memcmp(s.bytes, (const uint8_t[]){0x16, 4, 0xA2, 0, 7, 1, 0x0E}, 7) == 0);
        wii_speaker_settings(6000, settings);
        check("6000 Hz is 2000, low byte first", settings[2] == 0xD0 && settings[3] == 0x07);
    }
    check("all the data, always", c.size == 3 && memcmp(c.bytes, (const uint8_t[]){0x12, 4, 0x37}, 3) == 0);
}

int main(void) {
    captured();
    buttons_and_lights();
    nunchuk_alone();
    nonsense();
    memory();
    commands();
    printf("%d checked, %d failed\n", checked, failed);
    return failed != 0;
}
