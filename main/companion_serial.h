#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Longest line the USB serial command reader accepts, including the NUL. */
#define COMPANION_SERIAL_LINE_MAX 64

typedef enum {
    COMPANION_SERIAL_CMD_UNKNOWN = 0, /* ignore silently */
    COMPANION_SERIAL_CMD_TOKEN,
    COMPANION_SERIAL_CMD_STATUS,
    COMPANION_SERIAL_CMD_GOAL,
    COMPANION_SERIAL_CMD_FOCUS,
    COMPANION_SERIAL_CMD_COMPANION,
    COMPANION_SERIAL_CMD_STANDBY,
    COMPANION_SERIAL_CMD_FEED,
    COMPANION_SERIAL_CMD_MEDICINE,
    COMPANION_SERIAL_CMD_PLAY,
    COMPANION_SERIAL_CMD_CLEAN,
    COMPANION_SERIAL_CMD_TIME,
    COMPANION_SERIAL_CMD_ACC,
    COMPANION_SERIAL_CMD_SCHEDULE,
    COMPANION_SERIAL_CMD_WEATHER,
    COMPANION_SERIAL_CMD_RESET_PET,
    COMPANION_SERIAL_CMD_BEHAVIOR,
    COMPANION_SERIAL_CMD_MOOD,
    COMPANION_SERIAL_CMD_EVENT,
    COMPANION_SERIAL_CMD_INVALID,     /* recognised command, bad arguments */
} companion_serial_command_t;

typedef struct {
    companion_serial_command_t command;
    uint32_t goal;    /* valid only for COMPANION_SERIAL_CMD_GOAL */
    bool continuous;  /* valid only for COMPANION_SERIAL_CMD_FOCUS */
    int64_t epoch;    /* valid only for COMPANION_SERIAL_CMD_TIME */
    uint8_t accessory;/* valid only for COMPANION_SERIAL_CMD_ACC */
    uint8_t wake_hour;/* valid only for COMPANION_SERIAL_CMD_SCHEDULE */
    uint8_t sleep_hour;/* valid only for COMPANION_SERIAL_CMD_SCHEDULE */
    uint8_t weather_mode; /* valid only for COMPANION_SERIAL_CMD_WEATHER (0=auto,1=clear,2=cloudy,3=rain,4=snow) */
    uint8_t event;    /* valid only for COMPANION_SERIAL_CMD_EVENT (1..8) */
} companion_serial_result_t;

/*
 * Parse one NUL-terminated line (CR/LF already stripped or not; both work).
 * No ESP-IDF, NVS or model dependency so it can be host-tested.
 */
void companion_serial_parse(const char *line, companion_serial_result_t *out);

#ifdef __cplusplus
}
#endif
