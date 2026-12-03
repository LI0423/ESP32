#include "deskpal_service.h"

#include <string.h>

#include "companion_schedule.h"
#include "config_store.h"
#include "network.h"
#include "weather.h"

companion_pet_action_result_t deskpal_service_pet_action(companion_pet_action_t action)
{
    return companion_model_pet_action(action);
}

void deskpal_service_timer_focus(bool continuous)
{
    companion_model_start_focus(continuous);
}

void deskpal_service_timer_companion(void)
{
    companion_model_enter_companion();
}

void deskpal_service_timer_standby(void)
{
    companion_model_standby_until_morning();
}

void deskpal_service_request_restart(void)
{
    companion_network_request_restart();
}

bool deskpal_service_start_legacy(void)
{
    return companion_model_start_legacy();
}

esp_err_t deskpal_service_config_get(companion_config_t *out)
{
    return companion_config_get(out);
}

esp_err_t deskpal_service_config_apply(const companion_config_t *config)
{
    esp_err_t err = companion_config_set(config);
    if (err == ESP_OK) {
        companion_model_set_daily_goal(config->daily_goal);
        companion_schedule_set_hours(config->wake_hour, config->sleep_hour);
        companion_model_set_accessory(config->accessory);
        companion_weather_trigger_refresh();
    }
    return err;
}

bool deskpal_service_token_valid(const char *token)
{
    companion_config_t config;
    if (!token || companion_config_get(&config) != ESP_OK || config.admin_token[0] == '\0')
        return false;
    const char *expected = config.admin_token;
    size_t a = strlen(token);
    size_t b = strlen(expected);
    unsigned char diff = (unsigned char)(a ^ b);
    for (size_t i = 0; i < a || i < b; i++) {
        unsigned char ca = i < a ? (unsigned char)token[i] : 0;
        unsigned char cb = i < b ? (unsigned char)expected[i] : 0;
        diff |= ca ^ cb;
    }
    return diff == 0;
}
