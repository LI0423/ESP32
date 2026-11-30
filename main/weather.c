#include "weather.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "config_store.h"
#include "network.h"

#define TAG "companion_weather"
#define WEATHER_REFRESH_MS  (30u * 60u * 1000u)
#define WEATHER_RETRY_MS    (5u * 60u * 1000u)
#define WEATHER_STALE_MS    (2u * 60u * 60u * 1000u)
#define WEATHER_BUF_SIZE    1024u

static TaskHandle_t s_weather_task = NULL;

typedef struct {
    char buf[WEATHER_BUF_SIZE];
    size_t len;
} http_buf_t;

companion_weather_t companion_weather_from_wmo(int wmo_code)
{
    if (wmo_code == 0) return COMPANION_WEATHER_CLEAR;
    if (wmo_code == 1 || wmo_code == 2 || wmo_code == 3 ||
        wmo_code == 45 || wmo_code == 48) {
        return COMPANION_WEATHER_CLOUDY;
    }
    if ((wmo_code >= 71 && wmo_code <= 77) || wmo_code == 85 || wmo_code == 86) {
        return COMPANION_WEATHER_SNOW;
    }
    if ((wmo_code >= 51 && wmo_code <= 67) ||
        (wmo_code >= 80 && wmo_code <= 82) ||
        (wmo_code >= 95 && wmo_code <= 99)) {
        return COMPANION_WEATHER_RAIN;
    }
    return COMPANION_WEATHER_CLEAR;
}

static esp_err_t weather_http_event(esp_http_client_event_t *evt)
{
    http_buf_t *acc = (http_buf_t *)evt->user_data;
    if (!acc) return ESP_OK;
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->data && evt->data_len > 0) {
        size_t avail = (WEATHER_BUF_SIZE - 1u) - acc->len;
        size_t copy = (size_t)evt->data_len < avail ? (size_t)evt->data_len : avail;
        if (copy > 0) {
            memcpy(acc->buf + acc->len, evt->data, copy);
            acc->len += copy;
            acc->buf[acc->len] = '\0';
        }
    }
    return ESP_OK;
}

static bool fetch_open_meteo(const char *lat, const char *lon,
                             companion_weather_t *out_weather, int8_t *out_temp)
{
    if (!lat || !lat[0] || !lon || !lon[0]) return false;
    char url[192];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
             "&current=weather_code,temperature_2m&timezone=auto",
             lat, lon);

    http_buf_t acc = {0};
    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 8000,
        .event_handler = weather_http_event,
        .user_data = &acc,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return false;

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (err != ESP_OK || status != 200 || acc.len == 0) {
        ESP_LOGW(TAG, "weather fetch skipped (err=%s status=%d)", esp_err_to_name(err), status);
        return false;
    }

    cJSON *root = cJSON_Parse(acc.buf);
    if (!root) return false;
    cJSON *cur = cJSON_GetObjectItemCaseSensitive(root, "current");
    cJSON *code = cur ? cJSON_GetObjectItemCaseSensitive(cur, "weather_code") : NULL;
    cJSON *temp = cur ? cJSON_GetObjectItemCaseSensitive(cur, "temperature_2m") : NULL;
    bool ok = false;
    if (cJSON_IsNumber(code)) {
        *out_weather = companion_weather_from_wmo(code->valueint);
        if (cJSON_IsNumber(temp)) {
            int t = (int)lround(temp->valuedouble);
            if (t < -60) t = -60;
            if (t > 60) t = 60;
            *out_temp = (int8_t)t;
        } else {
            *out_temp = -128;
        }
        ok = true;
    }
    cJSON_Delete(root);
    return ok;
}

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void weather_task(void *arg)
{
    (void)arg;
    bool has_live = false;
    uint32_t last_ok_ms = 0;

    /* Give Wi-Fi a brief moment to settle after boot. */
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(5000));

    for (;;) {
        companion_config_t cfg;
        bool configured = (companion_config_get(&cfg) == ESP_OK &&
                           cfg.weather_lat[0] != '\0' && cfg.weather_lon[0] != '\0');
        uint32_t wait_ms = WEATHER_RETRY_MS;

        if (!configured) {
            if (has_live) {
                has_live = false;
                companion_model_set_weather(COMPANION_WEATHER_CLEAR, -128, false);
            }
            wait_ms = WEATHER_REFRESH_MS;
        } else if (!companion_network_is_connected()) {
            if (has_live && (uint32_t)(now_ms() - last_ok_ms) > WEATHER_STALE_MS) {
                has_live = false;
                companion_model_set_weather(COMPANION_WEATHER_CLEAR, -128, false);
            }
            wait_ms = 15000u;
        } else {
            companion_weather_t w = COMPANION_WEATHER_CLEAR;
            int8_t temp_c = -128;
            if (fetch_open_meteo(cfg.weather_lat, cfg.weather_lon, &w, &temp_c)) {
                has_live = true;
                last_ok_ms = now_ms();
                companion_model_set_weather(w, temp_c, true);
                ESP_LOGI(TAG, "weather synced: %d (%dC)", (int)w, (int)temp_c);
                wait_ms = WEATHER_REFRESH_MS;
            } else if (has_live && (uint32_t)(now_ms() - last_ok_ms) > WEATHER_STALE_MS) {
                has_live = false;
                companion_model_set_weather(COMPANION_WEATHER_CLEAR, -128, false);
            }
        }

        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(wait_ms));
    }
}

void companion_weather_start(void)
{
    if (s_weather_task) return;
    if (xTaskCreate(weather_task, "deskpal_wx", 6144, NULL, 2, &s_weather_task) != pdPASS) {
        ESP_LOGW(TAG, "weather task create failed; staying clear");
        s_weather_task = NULL;
    }
}

void companion_weather_trigger_refresh(void)
{
    if (s_weather_task) xTaskNotifyGive(s_weather_task);
}
