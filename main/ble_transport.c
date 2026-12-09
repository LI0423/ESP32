#include "ble_transport.h"

#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "companion_behavior.h"
#include "companion_model.h"
#include "companion_progress.h"
#include "companion_schedule.h"
#include "companion_ui.h"
#include "deskpal_service.h"
#include "network.h"
#include "ota.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "host/ble_uuid.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define TAG "deskpal_ble"

/* ESP-NimBLE config store (NVS-backed bonding keys). */
void ble_store_config_init(void);

/* Custom 128-bit UUIDs for the DeskPal GATT service. */
#define UUID_PREFIX 0x44, 0x65, 0x73, 0x6b, 0x50, 0x61, 0x6c, 0x00, 0x42, 0x4c, 0x45, 0x00
static const ble_uuid128_t gatt_svc_uuid =
    BLE_UUID128_INIT(UUID_PREFIX, 0x53, 0x56, 0x43, 0x01);
static const ble_uuid128_t status_chr_uuid =
    BLE_UUID128_INIT(UUID_PREFIX, 0x53, 0x54, 0x41, 0x54);
static const ble_uuid128_t control_chr_uuid =
    BLE_UUID128_INIT(UUID_PREFIX, 0x43, 0x54, 0x52, 0x4c);
static const ble_uuid128_t event_chr_uuid =
    BLE_UUID128_INIT(UUID_PREFIX, 0x45, 0x56, 0x4e, 0x54);
static const ble_uuid128_t token_chr_uuid =
    BLE_UUID128_INIT(UUID_PREFIX, 0x54, 0x4f, 0x4b, 0x4e);
static const ble_uuid128_t config_chr_uuid =
    BLE_UUID128_INIT(UUID_PREFIX, 0x43, 0x4f, 0x4e, 0x46);
static const ble_uuid128_t status_json_chr_uuid =
    BLE_UUID128_INIT(UUID_PREFIX, 0x53, 0x4a, 0x53, 0x4e);

/* EVENT payload: opcode, status (0 ok / 1 error), detail code. */
enum {
    EVT_OK = 0,
    EVT_AUTH_REQUIRED = 1,
    EVT_BAD_OPCODE = 2,
    EVT_ACTION_REJECTED = 3,
};

/* Packed prototype status: version, phase, remaining (2B), satiety, health,
 * mood, hygiene, food, medicine, stage, sick, online, time_valid, weather. */
#define STATUS_LEN 16
static int gap_event(struct ble_gap_event *event, void *arg);

static uint16_t s_status_handle;
static uint16_t s_control_handle;
static uint16_t s_event_handle;
static uint16_t s_token_handle;
static uint16_t s_config_handle;
static uint16_t s_status_json_handle;
static bool s_authed;
static bool s_connected;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;

static void fill_status(uint8_t out[STATUS_LEN])
{
    companion_state_t state;
    companion_model_snapshot(&state);
    memset(out, 0, STATUS_LEN);
    out[0] = 1; /* schema version */
    out[1] = (uint8_t)state.phase;
    out[2] = (uint8_t)(state.remaining_seconds & 0xff);
    out[3] = (uint8_t)(state.remaining_seconds >> 8u);
    out[4] = state.pet.satiety;
    out[5] = state.pet.health;
    out[6] = state.pet.mood;
    out[7] = state.pet.hygiene;
    out[8] = state.pet.food;
    out[9] = state.pet.medicine;
    out[10] = state.pet.stage;
    out[11] = state.pet.sick ? 1u : 0u;
    out[12] = state.online ? 1u : 0u;
    out[13] = state.time_valid ? 1u : 0u;
    out[14] = (uint8_t)state.weather;
    out[15] = 0;
}

static int status_access(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    uint8_t value[STATUS_LEN];

    switch (ctxt->op) {
    case BLE_GATT_ACCESS_OP_READ_CHR:
        fill_status(value);
        return os_mbuf_append(ctxt->om, value, sizeof(value));
    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}

static void send_event(uint8_t opcode, uint8_t status, uint8_t detail)
{
    if (!s_connected || s_event_handle == 0) return;
    uint8_t payload[3] = {opcode, status, detail};
    struct os_mbuf *om = ble_hs_mbuf_from_flat(payload, sizeof(payload));
    if (om) ble_gatts_notify_custom(s_conn_handle, s_event_handle, om);
}

static int control_access(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;
    uint8_t buf[8] = {0};
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf), &len) != 0 || len < 1)
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    uint8_t op = buf[0];
    ESP_LOGI(TAG, "CONTROL write op=0x%02x len=%u auth=%d", op, (unsigned)len, s_authed);
    if (pad_ota_is_busy()) {
        send_event(op, EVT_ACTION_REJECTED, 0); /* BLE paused during OTA */
        return 0;
    }
    if (!s_authed) {
        send_event(op, EVT_AUTH_REQUIRED, 0);
        return 0;
    }
    switch (op) {
    case 0x10: /* feed */
    case 0x11: /* play */
    case 0x12: /* clean */
    case 0x13: { /* medicine */
        companion_pet_action_t action;
        switch (op) {
        case 0x10: action = COMPANION_PET_ACTION_FEED; break;
        case 0x11: action = COMPANION_PET_ACTION_PLAY; break;
        case 0x12: action = COMPANION_PET_ACTION_CLEAN; break;
        default:   action = COMPANION_PET_ACTION_MEDICINE; break;
        }
        companion_pet_action_result_t result = deskpal_service_pet_action(action);
        send_event(op, result == COMPANION_PET_ACTION_OK || result == COMPANION_PET_ACTION_OVERFED
                      ? EVT_OK : EVT_ACTION_REJECTED, (uint8_t)result);
        break;
    }
    case 0x20: /* focus; buf[1]=continuous */
        deskpal_service_timer_focus(len > 1 && buf[1] != 0);
        send_event(op, EVT_OK, 0);
        break;
    case 0x21: /* companion */
        deskpal_service_timer_companion();
        send_event(op, EVT_OK, 0);
        break;
    case 0x22: /* standby */
        deskpal_service_timer_standby();
        send_event(op, EVT_OK, 0);
        break;
    case 0x40: /* reboot */
        deskpal_service_request_restart();
        send_event(op, EVT_OK, 0);
        break;
    case 0x50: /* legacy */
        send_event(op, deskpal_service_start_legacy() ? EVT_OK : EVT_ACTION_REJECTED, 0);
        break;
    default:
        send_event(op, EVT_BAD_OPCODE, 0);
        break;
    }
    return 0;
}

static int token_access(uint16_t conn_handle, uint16_t attr_handle,
                        struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;
    char buf[65] = {0};
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf) - 1, &len) != 0)
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    buf[len] = '\0';
    s_authed = deskpal_service_token_valid(buf);
    ESP_LOGI(TAG, "TOKEN write len=%u auth=%d", (unsigned)len, s_authed);
    send_event(0x00, s_authed ? EVT_OK : EVT_AUTH_REQUIRED, 0);
    return 0;
}

static const char *weather_name(companion_weather_t w)
{
    switch (w) {
    case COMPANION_WEATHER_CLOUDY: return "cloudy";
    case COMPANION_WEATHER_RAIN: return "rain";
    case COMPANION_WEATHER_SNOW: return "snow";
    case COMPANION_WEATHER_CLEAR:
    default: return "clear";
    }
}

static int status_json_access(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR) return BLE_ATT_ERR_UNLIKELY;
    companion_state_t st;
    companion_model_snapshot(&st);

    cJSON *root = cJSON_CreateObject();
    cJSON *t = cJSON_AddObjectToObject(root, "t");
    cJSON *p = cJSON_AddObjectToObject(root, "p");
    cJSON_AddStringToObject(t, "ph", companion_phase_name(st.phase));
    cJSON_AddBoolToObject(t, "cf", st.continuous_focus);
    cJSON_AddNumberToObject(t, "sk", st.streak);
    cJSON_AddNumberToObject(t, "cs", st.completed_sessions);
    cJSON_AddNumberToObject(t, "dg", st.daily_goal);
    cJSON_AddStringToObject(p, "st", companion_pet_stage_name((companion_pet_stage_t)st.pet.stage));
    cJSON_AddNumberToObject(p, "age", st.pet.age_days);
    cJSON_AddNumberToObject(p, "sa", st.pet.satiety);
    cJSON_AddNumberToObject(p, "h", st.pet.health);
    cJSON_AddNumberToObject(p, "mo", st.pet.mood);
    cJSON_AddNumberToObject(p, "hy", st.pet.hygiene);
    cJSON_AddNumberToObject(p, "f", st.pet.food);
    cJSON_AddNumberToObject(p, "md", st.pet.medicine);
    cJSON_AddNumberToObject(p, "x", st.pet.xp);
    cJSON_AddNumberToObject(p, "fc", st.pet.focus_count);
    cJSON_AddNumberToObject(p, "b", st.pet.bond);
    cJSON_AddStringToObject(p, "pr", companion_pet_personality_name(
        (companion_pet_personality_t)st.pet.personality));
    cJSON_AddStringToObject(p, "q", companion_pet_quirk_name(
        (companion_pet_quirk_t)st.pet.daily_quirk));
    cJSON_AddBoolToObject(p, "si", st.pet.sick);
    cJSON_AddBoolToObject(p, "lo", companion_pet_is_lonely(&st.pet, st.time_valid, (int64_t)time(NULL)));
    cJSON_AddBoolToObject(p, "en", companion_pet_is_energetic(&st.pet));
    cJSON_AddBoolToObject(p, "go", companion_pet_is_golden(&st.pet));
    cJSON_AddNumberToObject(p, "fcd", 0);
    cJSON_AddNumberToObject(p, "pcd", 0);
    cJSON_AddNumberToObject(p, "ccd", 0);
    cJSON_AddNumberToObject(p, "mcd", 0);
    cJSON_AddStringToObject(root, "wx", weather_name(st.weather));
    cJSON_AddBoolToObject(root, "wv", st.weather_valid);
    cJSON_AddNumberToObject(root, "wt", st.weather_temp_c);
    cJSON_AddStringToObject(root, "lt", st.clock);
    cJSON_AddBoolToObject(root, "on", st.online);

    /*
     * Web journal channel (PET_BEHAVIOR_LOGIC.md 9.5, BALANCE_SHEET.md 10.3).
     * p/s/a = the three need lines, ev = today's director event, mk/md = the
     * strongest micro-memory the reason copy may cite, dy = age in days so the
     * page can phrase "a few days ago" without another read.
     * Kept tiny on purpose: STATUS_JSON must stay well under the 512B MTU cap.
     */
    companion_behavior_t *behavior = companion_ui_behavior();
    if (behavior) {
        cJSON *mood = cJSON_AddObjectToObject(root, "mood");
        cJSON_AddNumberToObject(mood, "p", behavior->approach);
        cJSON_AddNumberToObject(mood, "s", behavior->return_home);
        cJSON_AddNumberToObject(mood, "a", behavior->autonomy);

        uint8_t today = companion_behavior_today_event(behavior);
        cJSON_AddNumberToObject(mood, "ev", today);

        /* Strongest memory still inside its decay window supplies the reason. */
        uint8_t best_kind = 0;
        uint8_t best_weight = 0;
        for (uint8_t i = 0; i < COMPANION_MEMORY_COUNT; i++) {
            uint8_t weight = companion_behavior_memory_weight(
                behavior, (companion_behavior_memory_kind_t)i);
            if (weight > best_weight) {
                best_weight = weight;
                best_kind = i;
            }
        }
        cJSON_AddNumberToObject(mood, "mk", best_kind);

        /* md = how many local days ago that memory happened (0 = today). The
         * memory ring stores a day_key, so use the same calendar helper the rest
         * of the firmware uses rather than hand-rolled date math. */
        int32_t memory_day = 0;
        for (size_t i = 0; i < sizeof(behavior->memory) / sizeof(behavior->memory[0]); i++) {
            if (behavior->memory[i].kind == best_kind &&
                behavior->memory[i].weight == best_weight) {
                memory_day = behavior->memory[i].day;
                break;
            }
        }
        int32_t age_days = st.pet.age_days > 9999u ? 9999 : (int32_t)st.pet.age_days;
        int32_t ago = 0;
        if (best_kind != 0 && memory_day > 0 && st.day_key > 0 &&
            companion_day_key_gap(memory_day, st.day_key) > 0) {
            ago = companion_day_key_gap(memory_day, st.day_key);
        }
        cJSON_AddNumberToObject(mood, "md", ago > 99 ? 99 : ago);
        cJSON_AddNumberToObject(mood, "dy", age_days);
        cJSON_AddNumberToObject(mood, "ph", behavior->director.phase);
    }

    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!text) return BLE_ATT_ERR_UNLIKELY;
    /* The web page reads this in one notification-free read; keep it well under
     * the 512 B ceiling so the mood object can never silently truncate it. */
    size_t length = strlen(text);
    if (length > 500u) {
        ESP_LOGW(TAG, "status_json %u B exceeds budget", (unsigned)length);
    }
    int rc = os_mbuf_append(ctxt->om, text, length);
    free(text);
    return rc;
}

static int config_access(uint16_t conn_handle, uint16_t attr_handle,
                         struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    companion_config_t cfg;
    if (deskpal_service_config_get(&cfg) != ESP_OK) return BLE_ATT_ERR_UNLIKELY;

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "wifi_ssid", cfg.wifi_ssid);
        cJSON_AddStringToObject(root, "ota_url", cfg.ota_url);
        cJSON_AddStringToObject(root, "pet_name", cfg.pet_name);
        cJSON_AddStringToObject(root, "legacy_log", cfg.legacy_log);
        cJSON_AddStringToObject(root, "weather_city", cfg.weather_city);
        cJSON_AddStringToObject(root, "weather_lat", cfg.weather_lat);
        cJSON_AddStringToObject(root, "weather_lon", cfg.weather_lon);
        cJSON_AddBoolToObject(root, "wifi_password_set", cfg.wifi_password[0] != '\0');
        cJSON_AddBoolToObject(root, "admin_token_set", cfg.admin_token[0] != '\0');
        cJSON_AddNumberToObject(root, "brightness", cfg.brightness);
        cJSON_AddNumberToObject(root, "daily_goal", cfg.daily_goal);
        cJSON_AddNumberToObject(root, "wake_hour", cfg.wake_hour);
        cJSON_AddNumberToObject(root, "sleep_hour", cfg.sleep_hour);
        cJSON_AddNumberToObject(root, "accessory", cfg.accessory);
        cJSON_AddNumberToObject(root, "generation", cfg.generation);
        char *text = cJSON_PrintUnformatted(root);
        cJSON_Delete(root);
        if (!text) return BLE_ATT_ERR_UNLIKELY;
        int rc = os_mbuf_append(ctxt->om, text, strlen(text));
        free(text);
        return rc;
    }
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;
    char buf[1024] = {0};
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof(buf) - 1, &len) != 0)
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    buf[len] = '\0';
    if (!s_authed) {
        send_event(0x06, EVT_AUTH_REQUIRED, 0);
        return 0;
    }
    cJSON *root = cJSON_Parse(buf);
    if (!root) {
        send_event(0x06, EVT_BAD_OPCODE, 0);
        return 0;
    }
#define BLE_CFG_STR(key, field) do {                                       \
        const cJSON *it = cJSON_GetObjectItemCaseSensitive(root, key);      \
        if (cJSON_IsString(it) && it->valuestring)                          \
            strlcpy(cfg.field, it->valuestring, sizeof(cfg.field));         \
    } while (0)
#define BLE_CFG_NUM(key, field) do {                                       \
        const cJSON *it = cJSON_GetObjectItemCaseSensitive(root, key);      \
        if (cJSON_IsNumber(it)) cfg.field = (uint8_t)it->valuedouble;       \
    } while (0)
    BLE_CFG_STR("wifi_ssid", wifi_ssid);
    BLE_CFG_STR("ota_url", ota_url);
    BLE_CFG_STR("pet_name", pet_name);
    BLE_CFG_STR("weather_city", weather_city);
    BLE_CFG_STR("weather_lat", weather_lat);
    BLE_CFG_STR("weather_lon", weather_lon);
    const cJSON *pwd = cJSON_GetObjectItemCaseSensitive(root, "wifi_password");
    if (cJSON_IsString(pwd) && pwd->valuestring && pwd->valuestring[0])
        strlcpy(cfg.wifi_password, pwd->valuestring, sizeof(cfg.wifi_password));
    const cJSON *clear = cJSON_GetObjectItemCaseSensitive(root, "clear_wifi_password");
    if (cJSON_IsTrue(clear)) cfg.wifi_password[0] = '\0';
    BLE_CFG_NUM("brightness", brightness);
    BLE_CFG_NUM("daily_goal", daily_goal);
    BLE_CFG_NUM("wake_hour", wake_hour);
    BLE_CFG_NUM("sleep_hour", sleep_hour);
    BLE_CFG_NUM("accessory", accessory);
#undef BLE_CFG_STR
#undef BLE_CFG_NUM
    cJSON_Delete(root);
    esp_err_t err = deskpal_service_config_apply(&cfg);
    send_event(0x06, err == ESP_OK ? EVT_OK : EVT_ACTION_REJECTED, 0);
    return 0;
}

static const struct ble_gatt_svc_def gatt_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &gatt_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = &status_chr_uuid.u,
                .access_cb = status_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_status_handle,
            },
            {
                .uuid = &control_chr_uuid.u,
                .access_cb = control_access,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC,
                .val_handle = &s_control_handle,
            },
            {
                .uuid = &event_chr_uuid.u,
                .access_cb = status_access,
                .flags = BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_event_handle,
            },
            {
                .uuid = &token_chr_uuid.u,
                .access_cb = token_access,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC,
                .val_handle = &s_token_handle,
            },
            {
                .uuid = &config_chr_uuid.u,
                .access_cb = config_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                        BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC,
                .val_handle = &s_config_handle,
            },
            {
                .uuid = &status_json_chr_uuid.u,
                .access_cb = status_json_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC,
                .val_handle = &s_status_json_handle,
            },
            {0},
        },
    },
    {0},
};

static void advertise(void)
{
    if (pad_ota_is_busy()) return; /* no BLE advertising while updating firmware */
    struct ble_gap_adv_params adv_params;
    struct ble_hs_adv_fields fields;
    uint8_t value[STATUS_LEN];
    int rc;

    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;
    const char *name = ble_svc_gap_device_name();
    fields.name = (uint8_t *)name;
    fields.name_len = strlen(name);
    fields.name_is_complete = 1;
    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv set fields failed: %d", rc);
        return;
    }

    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    rc = ble_gap_adv_start(BLE_OWN_ADDR_RANDOM, NULL, BLE_HS_FOREVER,
                          &adv_params, gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "advertising failed: %d", rc);
        return;
    }
    ESP_LOGI(TAG, "advertising as DeskPal; STATUS handle=%u", (unsigned)s_status_handle);

    /* One initial notification proves the notify path works. */
    if (s_connected && s_status_handle != 0) {
        fill_status(value);
        struct os_mbuf *om = ble_hs_mbuf_from_flat(value, sizeof(value));
        if (om) ble_gatts_notify_custom(s_conn_handle, s_status_handle, om);
    }
}

static void on_sync(void)
{
    /* Fixed random static address derived from the chip MAC. Gives the device
     * a stable BLE identity independent of stale peer bonding records. */
    uint8_t addr[6] = {0};
    if (esp_read_mac(addr, ESP_MAC_WIFI_STA) == ESP_OK) {
        addr[0] ^= 0x5a; /* distinct stable identity for NVS-persisted bonds */
        addr[5] |= 0xc0; /* random static-identity bit */
        if (ble_hs_id_set_rnd(addr) != 0) ESP_LOGW(TAG, "set random addr failed");
    }
    advertise();
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "BLE reset, reason=%d", reason);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        s_connected = event->connect.status == 0;
        s_conn_handle = s_connected ? event->connect.conn_handle : BLE_HS_CONN_HANDLE_NONE;
        if (s_connected) {
            /* Trigger LE Secure Connections pairing from the peripheral so
             * macOS/Web Bluetooth does not need an explicit pair() call. */
            int sec_rc = ble_gap_security_initiate(event->connect.conn_handle);
            ESP_LOGI(TAG, "security initiate rc=%d", sec_rc);
            uint16_t def = 0;
            s_authed = false;
            ble_gatts_find_chr(&gatt_svc_uuid.u, &status_chr_uuid.u, &def, &s_status_handle);
            ble_gatts_find_chr(&gatt_svc_uuid.u, &event_chr_uuid.u, &def, &s_event_handle);
            ble_gatts_find_chr(&gatt_svc_uuid.u, &token_chr_uuid.u, &def, &s_token_handle);
            ble_gatts_find_chr(&gatt_svc_uuid.u, &config_chr_uuid.u, &def, &s_config_handle);
            ble_gatts_find_chr(&gatt_svc_uuid.u, &status_json_chr_uuid.u, &def, &s_status_json_handle);
            ESP_LOGI(TAG, "handles status=%u event=%u token=%u config=%u json=%u",
                     s_status_handle, s_event_handle, s_token_handle, s_config_handle,
                     s_status_json_handle);
        }
        ESP_LOGI(TAG, "BLE %s (handle=%u)", s_connected ? "connected" : "connect failed",
                 (unsigned)event->connect.conn_handle);
        if (!s_connected) advertise();
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        s_connected = false;
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        ESP_LOGI(TAG, "BLE disconnected, reason=%d", event->disconnect.reason);
        advertise();
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == s_status_handle &&
            event->subscribe.cur_notify) {
            uint8_t value[STATUS_LEN];
            fill_status(value);
            struct os_mbuf *om = ble_hs_mbuf_from_flat(value, sizeof(value));
            if (om) ble_gatts_notify_custom(event->subscribe.conn_handle,
                                      s_status_handle, om);
        }
        break;
    default:
        break;
    }
    return 0;
}

static void ble_host_task(void *arg)
{
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void deskpal_ble_start(void)
{
    int rc = nimble_port_init();
    if (rc != ESP_OK) {
        ESP_LOGE(TAG, "nimble init failed: %d", rc);
        return;
    }
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;
    /* Bonded LE Secure Connections; no display, so Just Works pairing. */
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_our_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC;
    ble_hs_cfg.sm_their_key_dist |= BLE_SM_PAIR_KEY_DIST_ENC;
    /* Persist bonding keys in NVS so pairing survives reboot. */
    ble_store_config_init();
    /* Register application GATT services before the host task starts. */
    ble_svc_gap_init();
    ble_svc_gatt_init();
    rc = ble_svc_gap_device_name_set("DeskPal");
    if (rc != 0) ESP_LOGW(TAG, "set name failed: %d", rc);
    rc = ble_gatts_count_cfg(gatt_services);
    if (rc == 0) rc = ble_gatts_add_svcs(gatt_services);
    ESP_LOGI(TAG, "GATT count/add rc=%d", rc);
    nimble_port_freertos_init(ble_host_task);
}

bool deskpal_ble_connected(void)
{
    return s_connected;
}
