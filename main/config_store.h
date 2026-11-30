#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "companion_pet.h"
#include "companion_progress.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define COMPANION_SSID_MAX       32
#define COMPANION_WIFI_PASS_MAX  64
#define COMPANION_URL_MAX        256
#define COMPANION_ADMIN_TOKEN_MAX 64
#define COMPANION_PET_NAME_MAX   16
#define COMPANION_LEGACY_LOG_MAX 160
#define COMPANION_WEATHER_CITY_MAX 24
#define COMPANION_WEATHER_COORD_MAX 16
#define COMPANION_PET_STORE_VERSION 3
#define COMPANION_PET_V2_STORE_VERSION 2
#define COMPANION_PET_V2_WIRE_SIZE 55u
#define COMPANION_PET_V2_STORE_SIZE (COMPANION_PET_V2_WIRE_SIZE + 1u)
/* Version byte + 73-byte payload = 74 bytes (55B v2 + 18B Phase 2 tail). */
#define COMPANION_PET_WIRE_SIZE 73u
#define COMPANION_PET_STORE_SIZE (COMPANION_PET_WIRE_SIZE + 1u)

typedef enum {
    COMPANION_ACC_AUTO = 0,
    COMPANION_ACC_NONE,
    COMPANION_ACC_GLASSES,
    COMPANION_ACC_CHEF,
    COMPANION_ACC_NIGHTCAP,
    COMPANION_ACC_BOW,
    COMPANION_ACC_CROWN,
    COMPANION_ACC_SHADES,
    COMPANION_ACC_COUNT
} companion_accessory_t;

typedef struct {
    char wifi_ssid[COMPANION_SSID_MAX + 1];
    char wifi_password[COMPANION_WIFI_PASS_MAX + 1];
    char ota_url[COMPANION_URL_MAX + 1];
    char admin_token[COMPANION_ADMIN_TOKEN_MAX + 1];
    char pet_name[COMPANION_PET_NAME_MAX + 1];
    char legacy_log[COMPANION_LEGACY_LOG_MAX + 1];
    char weather_city[COMPANION_WEATHER_CITY_MAX + 1];
    char weather_lat[COMPANION_WEATHER_COORD_MAX + 1];
    char weather_lon[COMPANION_WEATHER_COORD_MAX + 1];
    uint8_t brightness;
    uint8_t daily_goal;
    uint8_t wake_hour;
    uint8_t sleep_hour;
    uint8_t accessory;
    uint8_t generation;
} companion_config_t;

typedef struct {
    bool valid;
    uint8_t phase;
    uint32_t remaining_seconds;
    uint32_t completed_sessions;
    uint32_t focus_seconds;
    uint32_t break_seconds;
    uint32_t celebrate_seconds;
    int64_t saved_epoch;
    int64_t standby_until_epoch;
    int32_t day_key;
    bool work_hours_override;
    uint32_t streak;
    bool goal_met_today;
    bool missed_day; /* legacy goal-based flag; no longer drives pet sickness */
} companion_timer_record_t;

typedef struct {
    bool valid;
    companion_pet_t pet;
} companion_pet_record_t;

esp_err_t companion_config_init(void);
esp_err_t companion_config_get(companion_config_t *out);
esp_err_t companion_config_set(const companion_config_t *config);
esp_err_t companion_config_set_wifi(const char *ssid, const char *password, bool clear_password);
esp_err_t companion_config_set_brightness(uint8_t brightness);
esp_err_t companion_config_set_daily_goal(uint8_t daily_goal);
esp_err_t companion_config_set_schedule(uint8_t wake_hour, uint8_t sleep_hour);
esp_err_t companion_config_set_accessory(uint8_t accessory);
esp_err_t companion_config_set_pet_name(const char *pet_name);
esp_err_t companion_config_set_weather(const char *city, const char *lat, const char *lon);
esp_err_t companion_config_record_legacy(const char *summary_entry);
esp_err_t companion_config_validate(const companion_config_t *config);
bool companion_config_has_wifi(void);
bool companion_config_url_valid(const char *url);

esp_err_t companion_store_load_timer(companion_timer_record_t *out);
esp_err_t companion_store_save_timer(const companion_timer_record_t *record);
esp_err_t companion_store_load_pet(companion_pet_record_t *out);
esp_err_t companion_store_save_pet(const companion_pet_record_t *record);

/* The old Desktop Status Pad used the same namespace and Wi-Fi keys. */
#define PAD_CONFIG_URL_MAX COMPANION_URL_MAX

#ifdef __cplusplus
}
#endif
