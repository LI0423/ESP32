#include "companion_serial.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "companion_progress.h"

static bool is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static const char *skip_space(const char *p)
{
    while (*p && is_space(*p)) p++;
    return p;
}

static bool word_is(const char *word, size_t length, const char *expected)
{
    size_t expected_length = strlen(expected);
    return length == expected_length && strncmp(word, expected, length) == 0;
}

/* Strict decimal: digits only, trailing spaces allowed, range checked by caller. */
static bool parse_uint(const char *text, uint32_t *out)
{
    const char *p = skip_space(text);
    if (*p < '0' || *p > '9') return false;
    uint32_t value = 0;
    while (*p >= '0' && *p <= '9') {
        value = value * 10u + (uint32_t)(*p - '0');
        if (value > 1000u) return false;
        p++;
    }
    if (*skip_space(p) != '\0') return false;
    *out = value;
    return true;
}

static bool parse_epoch(const char *text, int64_t *out)
{
    const char *p = skip_space(text);
    if (*p < '0' || *p > '9') return false;
    uint64_t value = 0;
    while (*p >= '0' && *p <= '9') {
        value = value * 10u + (uint64_t)(*p - '0');
        if (value > 4102444800ULL) return false; /* year 2100 */
        p++;
    }
    if (*skip_space(p) != '\0' || value < 1700000000ULL) return false;
    *out = (int64_t)value;
    return true;
}

void companion_serial_parse(const char *line, companion_serial_result_t *out)
{
    if (!out) return;
    out->command = COMPANION_SERIAL_CMD_UNKNOWN;
    out->goal = 0;
    out->continuous = false;
    out->epoch = 0;
    out->accessory = 0;
    out->wake_hour = 8;
    out->sleep_hour = 22;
    out->weather_mode = 0;
    out->event = 0;
    if (!line) return;

    const char *p = skip_space(line);
    const char *word = p;
    while (*p && !is_space(*p)) p++;
    size_t word_length = (size_t)(p - word);
    const char *rest = skip_space(p);
    bool no_args = (*rest == '\0');

    if (word_length == 0) return; /* blank line: ignore */

    if (word_is(word, word_length, "token")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_TOKEN : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "status")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_STATUS : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "behavior")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_BEHAVIOR : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "mood")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_MOOD : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "event")) {
        uint32_t event = 0;
        if (!parse_uint(rest, &event) || event < 1u || event > 8u) {
            out->command = COMPANION_SERIAL_CMD_INVALID;
            return;
        }
        out->command = COMPANION_SERIAL_CMD_EVENT;
        out->event = (uint8_t)event;
        return;
    }
    if (word_is(word, word_length, "focus")) {
        if (no_args) {
            out->command = COMPANION_SERIAL_CMD_FOCUS;
            out->continuous = false;
            return;
        }
        const char *arg = rest;
        const char *arg_end = arg;
        while (*arg_end && !is_space(*arg_end)) arg_end++;
        if (word_is(arg, (size_t)(arg_end - arg), "continuous") &&
            *skip_space(arg_end) == '\0') {
            out->command = COMPANION_SERIAL_CMD_FOCUS;
            out->continuous = true;
            return;
        }
        out->command = COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "companion") || word_is(word, word_length, "stop")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_COMPANION : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "standby")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_STANDBY : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "feed")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_FEED : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "medicine")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_MEDICINE : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "play")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_PLAY : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "clean")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_CLEAN : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "reset")) {
        out->command = no_args ? COMPANION_SERIAL_CMD_RESET_PET : COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "time")) {
        int64_t epoch = 0;
        if (!parse_epoch(rest, &epoch)) {
            out->command = COMPANION_SERIAL_CMD_INVALID;
            return;
        }
        out->command = COMPANION_SERIAL_CMD_TIME;
        out->epoch = epoch;
        return;
    }
    if (word_is(word, word_length, "acc")) {
        const char *arg = rest;
        const char *arg_end = arg;
        while (*arg_end && !is_space(*arg_end)) arg_end++;
        size_t alen = (size_t)(arg_end - arg);
        if (alen == 0 || *skip_space(arg_end) != '\0') {
            out->command = COMPANION_SERIAL_CMD_INVALID;
            return;
        }
        static const char *const k_acc[8] = {
            "auto", "none", "glasses", "chef", "nightcap", "bow", "crown", "shades"
        };
        for (uint8_t i = 0; i < 8; i++) {
            if (word_is(arg, alen, k_acc[i])) {
                out->command = COMPANION_SERIAL_CMD_ACC;
                out->accessory = i;
                return;
            }
        }
        out->command = COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "schedule")) {
        const char *p1 = rest;
        if (*p1 < '0' || *p1 > '9') {
            out->command = COMPANION_SERIAL_CMD_INVALID;
            return;
        }
        uint32_t wake = 0;
        while (*p1 >= '0' && *p1 <= '9') {
            wake = wake * 10u + (uint32_t)(*p1 - '0');
            if (wake > 24u) { out->command = COMPANION_SERIAL_CMD_INVALID; return; }
            p1++;
        }
        if (!is_space(*p1)) {
            out->command = COMPANION_SERIAL_CMD_INVALID;
            return;
        }
        uint32_t sleep = 0;
        if (!parse_uint(p1, &sleep) || wake > 22u || sleep < 1u || sleep > 24u || wake >= sleep) {
            out->command = COMPANION_SERIAL_CMD_INVALID;
            return;
        }
        out->command = COMPANION_SERIAL_CMD_SCHEDULE;
        out->wake_hour = (uint8_t)wake;
        out->sleep_hour = (uint8_t)sleep;
        return;
    }
    if (word_is(word, word_length, "weather")) {
        const char *arg = rest;
        const char *arg_end = arg;
        while (*arg_end && !is_space(*arg_end)) arg_end++;
        size_t alen = (size_t)(arg_end - arg);
        if (alen == 0 || *skip_space(arg_end) != '\0') {
            out->command = COMPANION_SERIAL_CMD_INVALID;
            return;
        }
        static const char *const k_weather[5] = {
            "auto", "clear", "cloudy", "rain", "snow"
        };
        for (uint8_t i = 0; i < 5; i++) {
            if (word_is(arg, alen, k_weather[i])) {
                out->command = COMPANION_SERIAL_CMD_WEATHER;
                out->weather_mode = i;
                return;
            }
        }
        out->command = COMPANION_SERIAL_CMD_INVALID;
        return;
    }
    if (word_is(word, word_length, "goal")) {
        uint32_t goal = 0;
        if (!parse_uint(rest, &goal) ||
            goal < COMPANION_DAILY_GOAL_MIN || goal > COMPANION_DAILY_GOAL_MAX) {
            out->command = COMPANION_SERIAL_CMD_INVALID;
            return;
        }
        out->command = COMPANION_SERIAL_CMD_GOAL;
        out->goal = goal;
    }
}
