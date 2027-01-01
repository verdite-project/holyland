/* The Wii Remote's reports and commands (port/sdk/wii_protocol.c), as WiiBrew documents them and a remote with MotionPlus
   inside on a Mayflash DolphinBar sends them (the captures in tests/wii_protocol_test.c): bytes in, a reading out.

   Pure: no device, no clock. port/sdk/wii_remote.c sends and receives. */
#ifndef PORT_WII_PROTOCOL_H
#define PORT_WII_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WII_REPORT_SIZE 22 /* the longest report, its id first */

/* The remote's buttons, as WiiReading.buttons has them */
#define WII_BUTTON_LEFT 0x0001u
#define WII_BUTTON_RIGHT 0x0002u
#define WII_BUTTON_DOWN 0x0004u
#define WII_BUTTON_UP 0x0008u
#define WII_BUTTON_PLUS 0x0010u
#define WII_BUTTON_TWO 0x0100u
#define WII_BUTTON_ONE 0x0200u
#define WII_BUTTON_B 0x0400u
#define WII_BUTTON_A 0x0800u
#define WII_BUTTON_MINUS 0x1000u
#define WII_BUTTON_HOME 0x8000u

/* What is at the remote's end, which decides how a report's last six bytes are read */
typedef enum {
    WII_ATTACHED_NOTHING,
    WII_ATTACHED_NUNCHUK,
    WII_ATTACHED_MOTION_PLUS,
    WII_ATTACHED_MOTION_PLUS_NUNCHUK /* the two in turns, a report each */
} WiiAttached;

typedef struct {
    float x, y, z;
} WiiVector;

/* The remote held level, its buttons up, pointing away: x to its left, y towards its back end, z up. A g each way. */
typedef struct {
    WiiVector zero, one_g; /* the raw reading (10 bits) of each axis at rest and under 1 g */
} WiiAccelerometer;

typedef struct {
    uint8_t low_x, centre_x, high_x, low_y, centre_y, high_y;
} WiiStick;

typedef struct {
    WiiAccelerometer accelerometer; /* the remote's */
    WiiAccelerometer nunchuk;
    WiiStick stick;
} WiiCalibration;
/* What a remote and a Nunchuk have when theirs cannot be read */
WiiCalibration wii_calibration_usual(void);
/* From the 10 bytes at the remote's memory 0x0016, and the 16 at the Nunchuk's 0xA40020, which start with its
   accelerometer's in the same form: 0, and nothing changed, when they make no sense */
int wii_calibration_accelerometer(const uint8_t *bytes, size_t size, WiiAccelerometer *out);
int wii_calibration_stick(const uint8_t *bytes, size_t size, WiiCalibration *out);

/* A light the camera sees: x 0 to 1023, y 0 to 767 */
typedef struct {
    int seen;
    int x, y;
} WiiLight;
#define WII_LIGHTS 4

/* One report's worth. Only what the report brings is there (the has_ flags). */
typedef struct {
    uint32_t buttons; /* WII_BUTTON_ */
    WiiVector acceleration_g;
    WiiLight lights[WII_LIGHTS];
    int has_nunchuk;
    float stick_x, stick_y; /* -1 to 1, right and up positive */
    int c, z;
    WiiVector nunchuk_acceleration_g; /* held level, its stick up: as the remote's */
    int has_turning;
    WiiVector turning_deg_s; /* MotionPlus, about its zero (wii_pointer.h finds that): x pitch, y roll, z yaw */
    int nunchuk_connected;   /* (MotionPlus) something is plugged into it */
} WiiReading;

/* A data report (WII_DATA_REPORT) read; 0 when it is another kind or too short */
#define WII_DATA_REPORT 0x37
int wii_report_read(const uint8_t *report, size_t size, WiiAttached attached, const WiiCalibration *calibration,
                    WiiReading *out);

/* ---- What is sent ------------------------------------------------------------------------------ */
/* A command's bytes, its report id first */
typedef struct {
    uint8_t bytes[WII_REPORT_SIZE];
    size_t size;
} WiiCommand;

/* Each command says again whether the motor runs, in its first byte */
WiiCommand wii_command_lights(int player_light, int motor); /* the four lights: 1 to 4 lit, 0 none */
WiiCommand wii_command_motor(int motor);
WiiCommand wii_command_ask_status(int motor);
WiiCommand wii_command_send_data(int motor); /* WII_DATA_REPORT, always, not only on a change */
WiiCommand wii_command_camera(uint8_t report, int motor); /* 0x13 and 0x1A: the camera's clock and its power */
typedef enum { WII_MEMORY, WII_REGISTERS } WiiSpace;
WiiCommand wii_command_read(WiiSpace space, uint32_t address, uint16_t count, int motor);
WiiCommand wii_command_write(uint32_t address, const uint8_t *data, size_t count, int motor); /* registers; 16 at most */

/* The speaker: fed, or not; muted, or not; its decoder's settings, for registers from WII_SPEAKER_SETTINGS on; and up to
   WII_SPEAKER_BYTES of sound */
#define WII_SPEAKER_BYTES 20
#define WII_SPEAKER_SETTINGS 0xA20001u
#define WII_SPEAKER_SETTINGS_SIZE 7
WiiCommand wii_command_speaker(int on, int motor);
WiiCommand wii_command_speaker_mute(int muted, int motor);
WiiCommand wii_command_speaker_restart(int motor); /* its decoder starts afresh, at WII_ADPCM_START */
WiiCommand wii_command_sound(const uint8_t *adpcm, size_t count, int motor);
void wii_speaker_settings(int hz, uint8_t out[WII_SPEAKER_SETTINGS_SIZE]);

/* ---- What comes back --------------------------------------------------------------------------- */
#define WII_STATUS_REPORT 0x20
#define WII_MEMORY_REPORT 0x21
#define WII_DONE_REPORT 0x22
/* The bytes a memory report brings from `address` (its low 16 bits are checked), at most `max`, into `out`: how many, or
   -1 for an error, another address or another report */
int wii_memory_read(const uint8_t *report, size_t size, uint32_t address, uint8_t *out, size_t max);
/* Whether a done report answers the command of this report id, and it went well */
/* (a status report) whether anything is attached, MotionPlus when it is on included */
int wii_status_attached(const uint8_t *report, size_t size);
int wii_done(const uint8_t *report, size_t size, uint8_t command);

/* What a six-byte id read from 0xA400FA or 0xA600FA names */
typedef enum { WII_ID_UNKNOWN, WII_ID_NUNCHUK, WII_ID_MOTION_PLUS } WiiId;
WiiId wii_id(const uint8_t *id, size_t size);

#ifdef __cplusplus
}
#endif

#endif
