#include "config_store.h"

#include "companion_progress.h"
#include "companion_schedule.h"

#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"

#define TAG "companion_cfg"
#define NVS_NAMESPACE "agentpad"

_Static_assert(COMPANION_PET_STORE_SIZE <= 96,
               "pet blob must stay compact in NVS");

#ifndef CONFIG_PAD_DEFAULT_BRIGHTNESS
#define CONFIG_PAD_DEFAULT_BRIGHTNESS 75
#endif

static SemaphoreHandle_t s_lock;
static companion_config_t s_config;
static bool s_loaded;

static int clamp_int(int value, int low, int high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static bool text_valid(const char *text, size_t max_len, bool allow_empty)
{
    if (!text) return false;
    size_t len = strnlen(text, max_len + 1);
    if (len > max_len || (!allow_empty && len == 0)) return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c < 0x20 || c == 0x7f) return false;
    }
    return true;
}

bool companion_config_url_valid(const char *url)
{
    if (!url) return false;
    if (url[0] == '\0') return true;
    if (!text_valid(url, COMPANION_URL_MAX, false)) return false;
    const char *host = NULL;
    if (!strncmp(url, "http://", 7)) host = url + 7;
    else if (!strncmp(url, "https://", 8)) host = url + 8;
    else return false;
    if (*host == '\0' || *host == '/' || *host == '?' || *host == '#') return false;
    for (const unsigned char *p = (const unsigned char *)url; *p; p++) {
        if (*p == '\\' || *p == '"' || *p == '<' || *p == '>' || *p == ' ') return false;
    }
    return true;
}

esp_err_t companion_config_validate(const companion_config_t *config)
{
    if (!config) return ESP_ERR_INVALID_ARG;
    if (!text_valid(config->wifi_ssid, COMPANION_SSID_MAX, true) ||
        !text_valid(config->wifi_password, COMPANION_WIFI_PASS_MAX, true) ||
        !text_valid(config->admin_token, COMPANION_ADMIN_TOKEN_MAX, true) ||
        !text_valid(config->pet_name, COMPANION_PET_NAME_MAX, true) ||
        !text_valid(config->legacy_log, COMPANION_LEGACY_LOG_MAX, true) ||
        !companion_config_url_valid(config->ota_url)) return ESP_ERR_INVALID_ARG;
    if (config->brightness < 5 || config->brightness > 100) return ESP_ERR_INVALID_ARG;
    if (config->daily_goal < COMPANION_DAILY_GOAL_MIN ||
        config->daily_goal > COMPANION_DAILY_GOAL_MAX) return ESP_ERR_INVALID_ARG;
    if (config->wake_hour > 22 || config->sleep_hour < 1 || config->sleep_hour > 24 ||
        config->wake_hour >= config->sleep_hour) return ESP_ERR_INVALID_ARG;
    if (config->accessory >= COMPANION_ACC_COUNT) return ESP_ERR_INVALID_ARG;
    return ESP_OK;
}

static void config_defaults(companion_config_t *config)
{
    memset(config, 0, sizeof(*config));
    strlcpy(config->pet_name, "Tangerine", sizeof(config->pet_name));
    config->brightness = (uint8_t)clamp_int(CONFIG_PAD_DEFAULT_BRIGHTNESS, 5, 100);
    config->daily_goal = (uint8_t)COMPANION_DAILY_GOAL_DEFAULT;
    config->wake_hour = 8;
    config->sleep_hour = 22;
    config->accessory = COMPANION_ACC_AUTO;
    config->generation = 1;
}

static esp_err_t read_string(nvs_handle_t nvs, const char *key, char *out,
                             size_t capacity, const char *fallback)
{
    strlcpy(out, fallback, capacity);
    size_t length = 0;
    esp_err_t err = nvs_get_blob(nvs, key, NULL, &length);
    if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_TYPE_MISMATCH ||
        err == ESP_ERR_INVALID_SIZE) return ESP_OK;
    if (err != ESP_OK) return err;
    if (length == 0 || length >= capacity) return ESP_OK;
    err = nvs_get_blob(nvs, key, out, &length);
    if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_TYPE_MISMATCH ||
        err == ESP_ERR_INVALID_SIZE) {
        strlcpy(out, fallback, capacity);
        return ESP_OK;
    }
    if (err != ESP_OK) return err;
    if (length == 0 || memchr(out, '\0', length) == NULL || out[length - 1] != '\0')
        strlcpy(out, fallback, capacity);
    return ESP_OK;
}

static esp_err_t read_i32(nvs_handle_t nvs, const char *key, int *out, int fallback)
{
    *out = fallback;
    int32_t value = 0;
    esp_err_t err = nvs_get_i32(nvs, key, &value);
    if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_TYPE_MISMATCH ||
        err == ESP_ERR_INVALID_SIZE) return ESP_OK;
    if (err != ESP_OK) return err;
    *out = (int)value;
    return ESP_OK;
}

static esp_err_t load_config(companion_config_t *config)
{
    companion_config_t defaults;
    config_defaults(&defaults);
    *config = defaults;

    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    err = read_string(nvs, "wifi_ssid", config->wifi_ssid,
                      sizeof(config->wifi_ssid), defaults.wifi_ssid);
    if (err == ESP_OK)
        err = read_string(nvs, "wifi_pass", config->wifi_password,
                          sizeof(config->wifi_password), defaults.wifi_password);
    if (err == ESP_OK)
        err = read_string(nvs, "ota_url", config->ota_url,
                          sizeof(config->ota_url), defaults.ota_url);
    if (err == ESP_OK)
        err = read_string(nvs, "admin_token_v2", config->admin_token,
                          sizeof(config->admin_token), defaults.admin_token);
    int brightness = defaults.brightness;
    if (err == ESP_OK) err = read_i32(nvs, "brightness", &brightness, defaults.brightness);
    if (err == ESP_OK) config->brightness = (uint8_t)clamp_int(brightness, 5, 100);
    int daily_goal = defaults.daily_goal;
    if (err == ESP_OK) err = read_i32(nvs, "daily_goal", &daily_goal, defaults.daily_goal);
    if (err == ESP_OK)
        config->daily_goal = (uint8_t)companion_progress_sanitize_goal((uint32_t)daily_goal);
    if (err == ESP_OK)
        err = read_string(nvs, "pet_name", config->pet_name,
                          sizeof(config->pet_name), defaults.pet_name);
    if (err == ESP_OK)
        err = read_string(nvs, "legacy_log", config->legacy_log,
                          sizeof(config->legacy_log), defaults.legacy_log);
    if (err == ESP_OK)
        err = read_string(nvs, "w_city", config->weather_city,
                          sizeof(config->weather_city), defaults.weather_city);
    if (err == ESP_OK)
        err = read_string(nvs, "w_lat", config->weather_lat,
                          sizeof(config->weather_lat), defaults.weather_lat);
    if (err == ESP_OK)
        err = read_string(nvs, "w_lon", config->weather_lon,
                          sizeof(config->weather_lon), defaults.weather_lon);
    int wake_hour = defaults.wake_hour;
    int sleep_hour = defaults.sleep_hour;
    int accessory = defaults.accessory;
    int generation = defaults.generation;
    if (err == ESP_OK) err = read_i32(nvs, "wake_hr", &wake_hour, defaults.wake_hour);
    if (err == ESP_OK) err = read_i32(nvs, "sleep_hr", &sleep_hour, defaults.sleep_hour);
    if (err == ESP_OK) err = read_i32(nvs, "acc_mode", &accessory, defaults.accessory);
    if (err == ESP_OK) err = read_i32(nvs, "legacy_gen", &generation, defaults.generation);
    if (err == ESP_OK) {
        if (wake_hour >= 0 && wake_hour <= 22 && sleep_hour >= 1 && sleep_hour <= 24 &&
            wake_hour < sleep_hour) {
            config->wake_hour = (uint8_t)wake_hour;
            config->sleep_hour = (uint8_t)sleep_hour;
        }
        if (accessory >= 0 && accessory < COMPANION_ACC_COUNT) {
            config->accessory = (uint8_t)accessory;
        }
        if (generation >= 1 && generation <= 99) {
            config->generation = (uint8_t)generation;
        }
    }
    nvs_close(nvs);
    if (err != ESP_OK) return err;

    if (companion_config_validate(config) != ESP_OK) {
        ESP_LOGW(TAG, "stored configuration invalid; using safe defaults");
        *config = defaults;
    }
    return ESP_OK;
}

static esp_err_t write_string(nvs_handle_t nvs, const char *key, const char *value)
{
    if (value[0] == '\0') {
        esp_err_t err = nvs_erase_key(nvs, key);
        return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
    }
    return nvs_set_blob(nvs, key, value, strlen(value) + 1);
}

static esp_err_t store_config(const companion_config_t *config)
{
    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;
    err = write_string(nvs, "wifi_ssid", config->wifi_ssid);
    if (err == ESP_OK) err = write_string(nvs, "wifi_pass", config->wifi_password);
    if (err == ESP_OK) err = write_string(nvs, "ota_url", config->ota_url);
    if (err == ESP_OK) err = write_string(nvs, "admin_token_v2", config->admin_token);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "brightness", config->brightness);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "daily_goal", config->daily_goal);
    if (err == ESP_OK) err = write_string(nvs, "pet_name", config->pet_name);
    if (err == ESP_OK) err = write_string(nvs, "legacy_log", config->legacy_log);
    if (err == ESP_OK) err = write_string(nvs, "w_city", config->weather_city);
    if (err == ESP_OK) err = write_string(nvs, "w_lat", config->weather_lat);
    if (err == ESP_OK) err = write_string(nvs, "w_lon", config->weather_lon);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "wake_hr", config->wake_hour);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "sleep_hr", config->sleep_hour);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "acc_mode", config->accessory);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "legacy_gen", config->generation);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    return err;
}

static esp_err_t ensure_admin_token_locked(void)
{
    if (s_config.admin_token[0]) return ESP_OK;
    uint32_t a = esp_random();
    uint32_t b = esp_random();
    uint32_t c = esp_random();
    snprintf(s_config.admin_token, sizeof(s_config.admin_token),
             "%08lx%08lx%08lx", (unsigned long)a, (unsigned long)b, (unsigned long)c);
    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;
    err = write_string(nvs, "admin_token_v2", s_config.admin_token);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err == ESP_OK)
        ESP_LOGW(TAG, "Admin token (also shown once): %s", s_config.admin_token);
    return err;
}

esp_err_t companion_config_init(void)
{
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (!s_lock) return ESP_ERR_NO_MEM;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_loaded) {
        xSemaphoreGive(s_lock);
        return ESP_OK;
    }
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS needs erase/reinit");
        err = nvs_flash_erase();
        if (err == ESP_OK) err = nvs_flash_init();
    }
    if (err == ESP_OK) err = load_config(&s_config);
    if (err == ESP_OK) err = ensure_admin_token_locked();
    if (err == ESP_OK) s_loaded = true;
    xSemaphoreGive(s_lock);
    if (err != ESP_OK) ESP_LOGE(TAG, "config init failed: %s", esp_err_to_name(err));
    return err;
}

esp_err_t companion_config_get(companion_config_t *out)
{
    if (!out || !s_lock) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!s_loaded) {
        xSemaphoreGive(s_lock);
        return ESP_ERR_INVALID_STATE;
    }
    *out = s_config;
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t companion_config_set(const companion_config_t *config)
{
    if (!config || !s_lock) return ESP_ERR_INVALID_ARG;
    esp_err_t err = companion_config_validate(config);
    if (err != ESP_OK) return err;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!s_loaded) {
        xSemaphoreGive(s_lock);
        return ESP_ERR_INVALID_STATE;
    }
    err = store_config(config);
    if (err == ESP_OK) s_config = *config;
    xSemaphoreGive(s_lock);
    return err;
}

esp_err_t companion_config_set_wifi(const char *ssid, const char *password, bool clear_password)
{
    companion_config_t next;
    esp_err_t err = companion_config_get(&next);
    if (err != ESP_OK) return err;
    if (ssid) {
        if (!text_valid(ssid, COMPANION_SSID_MAX, true)) return ESP_ERR_INVALID_ARG;
        strlcpy(next.wifi_ssid, ssid, sizeof(next.wifi_ssid));
    }
    if (clear_password) {
        if (password && password[0]) return ESP_ERR_INVALID_ARG;
        next.wifi_password[0] = '\0';
    } else if (password && password[0]) {
        if (!text_valid(password, COMPANION_WIFI_PASS_MAX, false)) return ESP_ERR_INVALID_ARG;
        strlcpy(next.wifi_password, password, sizeof(next.wifi_password));
    }
    return companion_config_set(&next);
}

esp_err_t companion_config_set_brightness(uint8_t brightness)
{
    if (brightness < 5 || brightness > 100) return ESP_ERR_INVALID_ARG;
    companion_config_t next;
    esp_err_t err = companion_config_get(&next);
    if (err != ESP_OK) return err;
    next.brightness = brightness;
    return companion_config_set(&next);
}

esp_err_t companion_config_set_daily_goal(uint8_t daily_goal)
{
    if (daily_goal < COMPANION_DAILY_GOAL_MIN || daily_goal > COMPANION_DAILY_GOAL_MAX)
        return ESP_ERR_INVALID_ARG;
    companion_config_t next;
    esp_err_t err = companion_config_get(&next);
    if (err != ESP_OK) return err;
    next.daily_goal = daily_goal;
    return companion_config_set(&next);
}

esp_err_t companion_config_set_schedule(uint8_t wake_hour, uint8_t sleep_hour)
{
    if (wake_hour > 22 || sleep_hour < 1 || sleep_hour > 24 || wake_hour >= sleep_hour)
        return ESP_ERR_INVALID_ARG;
    companion_config_t next;
    esp_err_t err = companion_config_get(&next);
    if (err != ESP_OK) return err;
    next.wake_hour = wake_hour;
    next.sleep_hour = sleep_hour;
    return companion_config_set(&next);
}

esp_err_t companion_config_set_accessory(uint8_t accessory)
{
    if (accessory >= COMPANION_ACC_COUNT) return ESP_ERR_INVALID_ARG;
    companion_config_t next;
    esp_err_t err = companion_config_get(&next);
    if (err != ESP_OK) return err;
    next.accessory = accessory;
    return companion_config_set(&next);
}

esp_err_t companion_config_set_pet_name(const char *pet_name)
{
    if (!pet_name || !text_valid(pet_name, COMPANION_PET_NAME_MAX, true))
        return ESP_ERR_INVALID_ARG;
    companion_config_t next;
    esp_err_t err = companion_config_get(&next);
    if (err != ESP_OK) return err;
    strlcpy(next.pet_name, pet_name[0] ? pet_name : "Tangerine", sizeof(next.pet_name));
    return companion_config_set(&next);
}

static bool coord_valid(const char *s)
{
    if (!s || !s[0]) return true; /* empty disables weather */
    size_t len = strlen(s);
    if (len > COMPANION_WEATHER_COORD_MAX) return false;
    bool has_digit = false;
    bool has_dot = false;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        if (c == '-' && i == 0) continue;
        if (c == '.' && !has_dot) { has_dot = true; continue; }
        if (c >= '0' && c <= '9') { has_digit = true; continue; }
        return false;
    }
    return has_digit;
}

esp_err_t companion_config_set_weather(const char *city, const char *lat, const char *lon)
{
    if (!city || !lat || !lon) return ESP_ERR_INVALID_ARG;
    if (!text_valid(city, COMPANION_WEATHER_CITY_MAX, true)) return ESP_ERR_INVALID_ARG;
    if (!coord_valid(lat) || !coord_valid(lon)) return ESP_ERR_INVALID_ARG;
    if ((lat[0] == '\0') != (lon[0] == '\0')) return ESP_ERR_INVALID_ARG;
    companion_config_t next;
    esp_err_t err = companion_config_get(&next);
    if (err != ESP_OK) return err;
    strlcpy(next.weather_city, city, sizeof(next.weather_city));
    strlcpy(next.weather_lat, lat, sizeof(next.weather_lat));
    strlcpy(next.weather_lon, lon, sizeof(next.weather_lon));
    return companion_config_set(&next);
}

esp_err_t companion_config_record_legacy(const char *summary_entry)
{
    if (!summary_entry || !summary_entry[0]) return ESP_ERR_INVALID_ARG;
    companion_config_t next;
    esp_err_t err = companion_config_get(&next);
    if (err != ESP_OK) return err;
    if (next.generation < 99) next.generation++;
    char combined[COMPANION_LEGACY_LOG_MAX + 1];
    strlcpy(combined, summary_entry, sizeof(combined));
    if (next.legacy_log[0]) {
        strlcat(combined, " | ", sizeof(combined));
        strlcat(combined, next.legacy_log, sizeof(combined));
    }
    strlcpy(next.legacy_log, combined, sizeof(next.legacy_log));
    return companion_config_set(&next);
}

bool companion_config_has_wifi(void)
{
    companion_config_t config;
    return companion_config_get(&config) == ESP_OK && config.wifi_ssid[0] != '\0';
}

esp_err_t companion_store_load_timer(companion_timer_record_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    int version = 0;
    err = read_i32(nvs, "tm_version", &version, 0);
    int phase = -1, remaining = -1, completed = -1;
    int focus = -1, break_seconds = -1, celebrate = -1;
    if (err == ESP_OK && (version == 1 || version == 2)) {
        err = read_i32(nvs, "tm_phase", &phase, -1);
        if (err == ESP_OK) err = read_i32(nvs, "tm_remaining", &remaining, -1);
        if (err == ESP_OK) err = read_i32(nvs, "tm_completed", &completed, -1);
        if (err == ESP_OK) err = read_i32(nvs, "tm_focus", &focus, -1);
        if (err == ESP_OK) err = read_i32(nvs, "tm_break", &break_seconds, -1);
        if (err == ESP_OK) err = read_i32(nvs, "tm_celebrate", &celebrate, -1);
    }
    int64_t saved_epoch = 0;
    int64_t standby_until = 0;
    int day_key = 0;
    int override = 0;
    if (err == ESP_OK && (version == 1 || version == 2)) {
        err = nvs_get_i64(nvs, "tm_saved_epoch", &saved_epoch);
        if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_TYPE_MISMATCH ||
            err == ESP_ERR_INVALID_SIZE) {
            saved_epoch = 0;
            err = ESP_OK;
        }
        if (err == ESP_OK) {
            /* NVS keys are limited to 15 chars; "tm_standby_til" is 14. */
            err = nvs_get_i64(nvs, "tm_standby_til", &standby_until);
            if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_TYPE_MISMATCH ||
                err == ESP_ERR_INVALID_SIZE) {
                standby_until = 0;
                err = ESP_OK;
            }
        }
        if (err == ESP_OK) err = read_i32(nvs, "tm_day_key", &day_key, 0);
        if (err == ESP_OK) err = read_i32(nvs, "tm_override", &override, 0);
    }
    int streak = 0;
    int goal_met = 0;
    int missed = 0;
    if (err == ESP_OK && (version == 1 || version == 2)) {
        err = read_i32(nvs, "tm_streak", &streak, 0);
        if (err == ESP_OK) err = read_i32(nvs, "tm_goal_met", &goal_met, 0);
        /* "tm_missed" is 9 chars, inside the 15-char NVS key limit. */
        if (err == ESP_OK) err = read_i32(nvs, "tm_missed", &missed, 0);
    }
    if (streak < 0 || streak > 1000000) streak = 0;
    if (goal_met != 1) goal_met = 0;
    if (missed != 1) missed = 0;
    nvs_close(nvs);
    if (err != ESP_OK) return err;

    uint32_t phase_total = 0;
    if (phase == 0) phase_total = (uint32_t)focus;
    else if (phase == 1) phase_total = (uint32_t)celebrate;
    else if (phase == 2) phase_total = (uint32_t)break_seconds;
    else if (phase == 3 || phase == 4) phase_total = 0;
    bool remaining_ok = (phase == 3 || phase == 4)
                            ? remaining == 0
                            : (remaining > 0 && (uint32_t)remaining <= phase_total);
    bool valid = (version == 1 || version == 2) && phase >= 0 && phase <= 4 && remaining_ok &&
                 completed >= 0 && completed <= 1000000 &&
                 focus >= 5 && focus <= 86400 &&
                 break_seconds >= 5 && break_seconds <= 86400 &&
                 celebrate >= 1 && celebrate <= 3600 && saved_epoch >= 0 &&
                 standby_until >= 0 && day_key >= 0 &&
                 (override == 0 || override == 1);
    if (valid) {
        out->valid = true;
        out->phase = (uint8_t)phase;
        out->remaining_seconds = (uint32_t)remaining;
        out->completed_sessions = (uint32_t)completed;
        out->focus_seconds = (uint32_t)focus;
        out->break_seconds = (uint32_t)break_seconds;
        out->celebrate_seconds = (uint32_t)celebrate;
        out->saved_epoch = saved_epoch;
        out->standby_until_epoch = standby_until;
        out->day_key = (int32_t)day_key;
        out->work_hours_override = override == 1;
        out->streak = (uint32_t)streak;
        out->goal_met_today = goal_met == 1;
        out->missed_day = missed == 1;
    }
    return ESP_OK;
}

esp_err_t companion_store_save_timer(const companion_timer_record_t *record)
{
    if (!record) return ESP_ERR_INVALID_ARG;
    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;
    err = nvs_set_i32(nvs, "tm_version", 1);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_phase", record->phase);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_remaining", (int32_t)record->remaining_seconds);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_completed", (int32_t)record->completed_sessions);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_focus", (int32_t)record->focus_seconds);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_break", (int32_t)record->break_seconds);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_celebrate", (int32_t)record->celebrate_seconds);
    if (err == ESP_OK) err = nvs_set_i64(nvs, "tm_saved_epoch", record->saved_epoch);
    /* NVS keys are limited to 15 chars; "tm_standby_til" is 14. */
    if (err == ESP_OK) err = nvs_set_i64(nvs, "tm_standby_til", record->standby_until_epoch);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_day_key", record->day_key);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_override", record->work_hours_override ? 1 : 0);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_streak", (int32_t)record->streak);
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_goal_met", record->goal_met_today ? 1 : 0);
    /* "tm_missed" is 9 chars, inside the 15-char NVS key limit. */
    if (err == ESP_OK) err = nvs_set_i32(nvs, "tm_missed", record->missed_day ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    return err;
}

static void wire_put_u8(uint8_t *wire, size_t *cursor, uint8_t value)
{
    wire[(*cursor)++] = value;
}

static void wire_put_u16(uint8_t *wire, size_t *cursor, uint16_t value)
{
    wire[(*cursor)++] = (uint8_t)value;
    wire[(*cursor)++] = (uint8_t)(value >> 8u);
}

static void wire_put_u32(uint8_t *wire, size_t *cursor, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) wire[(*cursor)++] = (uint8_t)(value >> (i * 8u));
}

static void wire_put_i32(uint8_t *wire, size_t *cursor, int32_t value)
{
    wire_put_u32(wire, cursor, (uint32_t)value);
}

static void wire_put_epoch(uint8_t *wire, size_t *cursor, int64_t value)
{
    wire_put_u32(wire, cursor, (uint32_t)value);
}

static bool wire_get_u8(const uint8_t *wire, size_t *cursor, uint8_t *out)
{
    if (*cursor >= COMPANION_PET_WIRE_SIZE) return false;
    *out = wire[(*cursor)++];
    return true;
}

static bool wire_get_u16(const uint8_t *wire, size_t *cursor, uint16_t *out)
{
    if (*cursor > COMPANION_PET_WIRE_SIZE - 2u) return false;
    uint16_t value = (uint16_t)wire[*cursor] | ((uint16_t)wire[*cursor + 1u] << 8u);
    *cursor += 2;
    *out = value;
    return true;
}

static bool wire_get_u32(const uint8_t *wire, size_t *cursor, uint32_t *out)
{
    if (*cursor > COMPANION_PET_WIRE_SIZE - 4u) return false;
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; i++) value |= (uint32_t)wire[(*cursor)++] << (i * 8u);
    *out = value;
    return true;
}

static bool wire_get_i32(const uint8_t *wire, size_t *cursor, int32_t *out)
{
    uint32_t value = 0;
    if (!wire_get_u32(wire, cursor, &value)) return false;
    *out = (int32_t)value;
    return true;
}

static bool wire_get_epoch(const uint8_t *wire, size_t *cursor, int64_t *out)
{
    uint32_t value = 0;
    if (!wire_get_u32(wire, cursor, &value)) return false;
    if (value != 0 && !companion_time_plausible(value)) return false;
    *out = value;
    return true;
}

static size_t encode_pet(uint8_t *wire, const companion_pet_t *pet)
{
    size_t cursor = 0;
    wire_put_u8(wire, &cursor, pet->satiety);
    wire_put_u8(wire, &cursor, pet->health);
    wire_put_u8(wire, &cursor, pet->mood);
    wire_put_u8(wire, &cursor, pet->hygiene);
    wire_put_u8(wire, &cursor, pet->food);
    wire_put_u8(wire, &cursor, pet->medicine);
    wire_put_u32(wire, &cursor, pet->xp);
    wire_put_u32(wire, &cursor, pet->focus_count);
    wire_put_i32(wire, &cursor, pet->born_day);
    wire_put_u16(wire, &cursor, (uint16_t)pet->age_days);
    wire_put_u8(wire, &cursor, pet->sick ? 1u : 0u);
    wire_put_u8(wire, &cursor, pet->sick_reason);
    wire_put_epoch(wire, &cursor, pet->last_fed_epoch);
    wire_put_epoch(wire, &cursor, pet->last_medicine_epoch);
    wire_put_epoch(wire, &cursor, pet->last_played_epoch);
    wire_put_epoch(wire, &cursor, pet->last_cleaned_epoch);
    wire_put_epoch(wire, &cursor, pet->last_update_epoch);
    wire_put_epoch(wire, &cursor, pet->hungry_since_epoch);
    wire_put_epoch(wire, &cursor, pet->dirty_since_epoch);
    wire_put_epoch(wire, &cursor, pet->overfeed_window_epoch);
    wire_put_u8(wire, &cursor, pet->overfeed_count);
    /* Schema v3 tail (18 bytes): bond, counts, personality, quirk, last interaction. */
    wire_put_u16(wire, &cursor, pet->bond);
    wire_put_u16(wire, &cursor, pet->feed_count);
    wire_put_u16(wire, &cursor, pet->care_count);
    wire_put_u16(wire, &cursor, pet->night_focus_count);
    wire_put_u8(wire, &cursor, pet->personality);
    wire_put_u8(wire, &cursor, pet->daily_quirk);
    wire_put_i32(wire, &cursor, pet->quirk_day);
    wire_put_epoch(wire, &cursor, pet->last_interaction_epoch);
    /* stage and fractional carry are derived/recomputed; do not persist them. */
    return cursor;
}

static bool decode_pet(companion_pet_t *pet, const uint8_t *wire, uint8_t version)
{
    companion_pet_reset(pet);
    size_t cursor = 0;
    uint8_t sick = 0;
    uint16_t age_days = 0;
    bool ok = wire_get_u8(wire, &cursor, &pet->satiety) &&
              wire_get_u8(wire, &cursor, &pet->health) &&
              wire_get_u8(wire, &cursor, &pet->mood) &&
              wire_get_u8(wire, &cursor, &pet->hygiene) &&
              wire_get_u8(wire, &cursor, &pet->food) &&
              wire_get_u8(wire, &cursor, &pet->medicine) &&
              wire_get_u32(wire, &cursor, &pet->xp) &&
              wire_get_u32(wire, &cursor, &pet->focus_count) &&
              wire_get_i32(wire, &cursor, &pet->born_day) &&
              wire_get_u16(wire, &cursor, &age_days) &&
              wire_get_u8(wire, &cursor, &sick) &&
              wire_get_u8(wire, &cursor, &pet->sick_reason) &&
              wire_get_epoch(wire, &cursor, &pet->last_fed_epoch) &&
              wire_get_epoch(wire, &cursor, &pet->last_medicine_epoch) &&
              wire_get_epoch(wire, &cursor, &pet->last_played_epoch) &&
              wire_get_epoch(wire, &cursor, &pet->last_cleaned_epoch) &&
              wire_get_epoch(wire, &cursor, &pet->last_update_epoch) &&
              wire_get_epoch(wire, &cursor, &pet->hungry_since_epoch) &&
              wire_get_epoch(wire, &cursor, &pet->dirty_since_epoch) &&
              wire_get_epoch(wire, &cursor, &pet->overfeed_window_epoch) &&
              wire_get_u8(wire, &cursor, &pet->overfeed_count);
    if (!ok || cursor != COMPANION_PET_V2_WIRE_SIZE || sick > 1 || age_days > 36500)
        return false;
    if (version == COMPANION_PET_STORE_VERSION) {
        ok = wire_get_u16(wire, &cursor, &pet->bond) &&
             wire_get_u16(wire, &cursor, &pet->feed_count) &&
             wire_get_u16(wire, &cursor, &pet->care_count) &&
             wire_get_u16(wire, &cursor, &pet->night_focus_count) &&
             wire_get_u8(wire, &cursor, &pet->personality) &&
             wire_get_u8(wire, &cursor, &pet->daily_quirk) &&
             wire_get_i32(wire, &cursor, &pet->quirk_day) &&
             wire_get_epoch(wire, &cursor, &pet->last_interaction_epoch);
        if (!ok || cursor != COMPANION_PET_WIRE_SIZE) return false;
    }
    pet->age_days = age_days;
    pet->sick = sick == 1;
    companion_pet_sanitize(pet);
    return companion_pet_valid(pet);
}

esp_err_t companion_store_load_pet(companion_pet_record_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;

    uint8_t wire[COMPANION_PET_STORE_SIZE];
    size_t length = sizeof(wire);
    err = nvs_get_blob(nvs, "pet_state", wire, &length);
    if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_TYPE_MISMATCH ||
        err == ESP_ERR_INVALID_SIZE || err == ESP_ERR_NVS_INVALID_LENGTH) {
        err = ESP_OK;
        length = 0;
    }
    nvs_close(nvs);
    if (err != ESP_OK) return err;
    bool is_v3 = (length == COMPANION_PET_STORE_SIZE && wire[0] == COMPANION_PET_STORE_VERSION);
    bool is_v2 = (length == COMPANION_PET_V2_STORE_SIZE && wire[0] == COMPANION_PET_V2_STORE_VERSION);
    if (!is_v3 && !is_v2) return ESP_OK;
    if (!decode_pet(&out->pet, wire + 1, wire[0])) {
        ESP_LOGW(TAG, "stored pet state invalid; using migration defaults");
        return ESP_OK;
    }
    if (is_v2) ESP_LOGI(TAG, "migrated pet NVS record from schema v2 to v3");
    out->valid = true;
    return ESP_OK;
}

static void erase_legacy_statuspad_keys(void)
{
    static const char *const keys[] = {
        "oc_url", "oc_token", "tool_map", "weather_city", "calendar_ics",
        "disp_pack", "rotate_sec", "page_count",
        "page_0", "page_1", "page_2", "page_3", "page_4", "page_5", "page_6", "page_7",
        "cal_r_gain", "cal_g_gain", "cal_b_gain",
        "cal_r_off", "cal_g_off", "cal_b_off",
    };
    nvs_handle_t nvs = 0;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) return;
    bool changed = false;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        esp_err_t err = nvs_erase_key(nvs, keys[i]);
        if (err == ESP_OK) changed = true;
        else if (err != ESP_ERR_NVS_NOT_FOUND)
            ESP_LOGW(TAG, "legacy key cleanup failed for %s: %s", keys[i], esp_err_to_name(err));
    }
    if (changed) {
        esp_err_t err = nvs_commit(nvs);
        if (err == ESP_OK) ESP_LOGI(TAG, "removed obsolete DesktopStatusPad keys for pet schema v2");
        else ESP_LOGW(TAG, "legacy key cleanup commit failed: %s", esp_err_to_name(err));
    }
    nvs_close(nvs);
}

esp_err_t companion_store_save_pet(const companion_pet_record_t *record)
{
    if (!record || !record->valid || !companion_pet_valid(&record->pet))
        return ESP_ERR_INVALID_ARG;
    uint8_t wire[COMPANION_PET_STORE_SIZE];
    wire[0] = COMPANION_PET_STORE_VERSION;
    if (encode_pet(wire + 1, &record->pet) != COMPANION_PET_WIRE_SIZE)
        return ESP_ERR_INVALID_SIZE;
    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(nvs, "pet_state", wire, sizeof(wire));
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        nvs_close(nvs);
        erase_legacy_statuspad_keys();
        err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
        if (err == ESP_OK) err = nvs_set_blob(nvs, "pet_state", wire, sizeof(wire));
    }
    if (err == ESP_OK) err = nvs_commit(nvs);
    if (nvs != 0) nvs_close(nvs);
    return err;
}
