#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "asset_store.h"
#include "companion_director.h"
#include "companion_model.h"
#include "companion_progress.h"
#include "companion_schedule.h"
#include "companion_serial.h"
#include "companion_timer.h"
#include "companion_ui.h"
#include "behavior_store.h"
#include "config_store.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lcd.h"
#include "network.h"
#include "ble_transport.h"
#include "ota.h"
#include "sdkconfig.h"
#include "weather.h"

#define TAG "deskpal"
#define SERVICE_PERIOD_MS 50u
#define UI_PERIOD_MS 100u

static SemaphoreHandle_t s_output_lock;
static companion_timer_t s_boot_timer;
static companion_timer_record_t s_boot_record;
static companion_pet_record_t s_boot_pet_record;
static bool s_restore_pending;
static bool s_timer_dirty;
static uint32_t s_behavior_saved_revision;

static void publish_status(void)
{
    companion_state_t state;
    companion_model_snapshot(&state);
    char ip[16];
    companion_network_get_ip(ip, sizeof(ip));
    char line[768];
    int length = snprintf(line, sizeof(line),
        "{\"v\":1,\"type\":\"status\",\"phase\":\"%s\",\"remaining\":%lu,"
        "\"total\":%lu,\"completed\":%lu,\"goal\":%lu,\"streak\":%lu,"
        "\"vitality\":\"%s\","
        "\"pet\":{\"stage\":\"%s\",\"personality\":\"%s\",\"quirk\":\"%s\","
        "\"age_days\":%lu,\"bond\":%u,\"satiety\":%u,"
        "\"health\":%u,\"mood\":%u,\"hygiene\":%u,\"food\":%u,"
        "\"medicine\":%u,\"xp\":%lu,\"focus_count\":%lu,\"sick\":%s,"
        "\"sick_reason\":\"%s\",\"lonely\":%s,\"energetic\":%s},"
        "\"online\":%s,\"time_valid\":%s,\"ip\":\"%s\","
        "\"standby\":%s,\"continuous_focus\":%s,\"clock\":\"%s\",\"date\":\"%s\"}\n",
        companion_phase_name(state.phase),
        (unsigned long)state.remaining_seconds,
        (unsigned long)state.total_seconds,
        (unsigned long)state.completed_sessions,
        (unsigned long)state.daily_goal,
        (unsigned long)state.streak,
        companion_vitality_name(state.vitality),
        companion_pet_stage_name((companion_pet_stage_t)state.pet.stage),
        companion_pet_personality_name((companion_pet_personality_t)state.pet.personality),
        companion_pet_quirk_name((companion_pet_quirk_t)state.pet.daily_quirk),
        (unsigned long)state.pet.age_days,
        state.pet.bond,
        state.pet.satiety, state.pet.health, state.pet.mood, state.pet.hygiene,
        state.pet.food, state.pet.medicine,
        (unsigned long)state.pet.xp,
        (unsigned long)state.pet.focus_count,
        state.pet.sick ? "true" : "false",
        companion_pet_sick_reason_name((companion_pet_sick_reason_t)state.pet.sick_reason),
        state.lonely ? "true" : "false",
        state.energetic ? "true" : "false",
        state.online ? "true" : "false",
        state.time_valid ? "true" : "false",
        ip,
        state.standby ? "true" : "false",
        state.continuous_focus ? "true" : "false",
        state.clock, state.date);
    if (length <= 0 || (size_t)length >= sizeof(line)) return;
    xSemaphoreTake(s_output_lock, portMAX_DELAY);
    fwrite(line, 1, (size_t)length, stdout);
    fflush(stdout);
    xSemaphoreGive(s_output_lock);
}

static void save_current_state(void)
{
    companion_persist_snapshot_t snap;
    companion_model_persist_snapshot(&snap);
    companion_state_t state;
    companion_model_snapshot(&state);
    companion_timer_record_t record = {
        .phase = (uint8_t)snap.phase,
        .remaining_seconds = snap.remaining_seconds,
        .completed_sessions = snap.completed_sessions,
        .focus_seconds = CONFIG_COMPANION_FOCUS_SECONDS,
        .break_seconds = CONFIG_COMPANION_BREAK_SECONDS,
        .celebrate_seconds = CONFIG_COMPANION_CELEBRATE_SECONDS,
        .saved_epoch = state.time_valid ? (int64_t)time(NULL) : 0,
        .standby_until_epoch = snap.standby_until_epoch,
        .day_key = snap.day_key,
        .work_hours_override = snap.work_hours_override,
        .streak = snap.streak,
        .goal_met_today = snap.goal_met_today,
        .missed_day = snap.missed_day,
    };
    companion_pet_record_t pet_record = {
        .valid = true,
        .pet = snap.pet,
    };
    esp_err_t err = companion_store_save_pet(&pet_record);
    if (err == ESP_OK) err = companion_store_save_timer(&record);
    if (err == ESP_OK) s_timer_dirty = false;
    else {
        s_timer_dirty = true;
        ESP_LOGW(TAG, "state save failed: %s", esp_err_to_name(err));
    }
}

static void prepare_boot_pet(void)
{
    memset(&s_boot_pet_record, 0, sizeof(s_boot_pet_record));
    esp_err_t err = companion_store_load_pet(&s_boot_pet_record);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "pet load failed: %s", esp_err_to_name(err));
        s_boot_pet_record.valid = false;
    }
    if (s_boot_pet_record.valid) return;

    /* Schema v2 migration: retain legacy focus history, never legacy sickness. */
    companion_pet_reset(&s_boot_pet_record.pet);
    if (s_boot_record.valid) {
        s_boot_pet_record.pet.focus_count = s_boot_record.completed_sessions;
        s_boot_pet_record.pet.xp = s_boot_record.completed_sessions > COMPANION_PET_XP_MAX / 20u
            ? COMPANION_PET_XP_MAX
            : s_boot_record.completed_sessions * 20u;
        s_boot_pet_record.pet.born_day = s_boot_record.day_key;
        s_boot_pet_record.pet.last_update_epoch = s_boot_record.saved_epoch;
        if (s_boot_pet_record.pet.born_day == 0 &&
            companion_time_plausible(s_boot_record.saved_epoch)) {
            time_t saved = (time_t)s_boot_record.saved_epoch;
            struct tm local = {0};
            if (localtime_r(&saved, &local))
                s_boot_pet_record.pet.born_day = companion_local_day_key(&local);
        }
    }
    companion_pet_sanitize(&s_boot_pet_record.pet);
    s_boot_pet_record.valid = true;
    ESP_LOGI(TAG, "pet schema v2 migrated: focus_count=%lu xp=%lu",
             (unsigned long)s_boot_pet_record.pet.focus_count,
             (unsigned long)s_boot_pet_record.pet.xp);
}

/*
 * Boot restore uses the stale-save-gap policy in companion_schedule.h.
 * We never fast-forward up to 7 days of wall clock or invent completed sessions.
 */
static void restore_from_epoch(void)
{
    if (!s_restore_pending || !companion_network_time_valid()) return;
    s_restore_pending = false;
    time_t now = time(NULL);
    companion_model_apply_boot_policy(true, (int64_t)now, s_boot_record.saved_epoch);
    s_timer_dirty = true;
}

static void apply_brightness_if_needed(void)
{
    uint8_t percent = 0;
    if (!companion_model_brightness_changed(&percent)) return;
    lcd_set_brightness(percent);
}

static void service_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    int64_t last_us = esp_timer_get_time();
    uint32_t elapsed_ms = 0;
    uint32_t last_save_attempt = 0;
    uint32_t last_behavior_save = 0;
    esp_task_wdt_add(NULL);
    for (;;) {
        esp_task_wdt_reset();
        companion_network_tick();
        pad_ota_tick();
        bool online = companion_network_is_connected();
        bool time_valid = companion_network_time_valid();
        companion_model_set_network(online);
        companion_model_set_time(time_valid);
        /* Apply boot policy before ticking so schedule rules do not race restore. */
        restore_from_epoch();

        int64_t now_us = esp_timer_get_time();
        int64_t delta_us = now_us - last_us;
        last_us = now_us;
        if (delta_us > 0) {
            elapsed_ms += (uint32_t)(delta_us / 1000);
            while (elapsed_ms >= 1000u) {
                elapsed_ms -= 1000u;
                companion_model_tick(1);
            }
        }
        if (companion_model_persist_requested()) save_current_state();
        apply_brightness_if_needed();
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        companion_behavior_t *behavior = companion_ui_behavior();
        if (behavior && behavior->memory_revision != s_behavior_saved_revision &&
            (uint32_t)(now_ms - last_behavior_save) >= 5000u) {
            if (behavior_store_save(behavior) == ESP_OK)
                s_behavior_saved_revision = behavior->memory_revision;
            last_behavior_save = now_ms;
        }
        if (s_timer_dirty && (uint32_t)(now_ms - last_save_attempt) >= 5000u) {
            save_current_state();
            last_save_attempt = now_ms;
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(SERVICE_PERIOD_MS));
    }
}

static void ui_task(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    uint32_t last_status = 0;
    uint32_t last_ota_render = 0;
    esp_task_wdt_add(NULL);
    for (;;) {
        esp_task_wdt_reset();
        uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        if (!pad_ota_is_busy() || (uint32_t)(now - last_ota_render) >= 1000u) {
            companion_state_t state;
            companion_model_snapshot(&state);
            companion_ui_render(&state);
            last_ota_render = now;
        }
        if ((uint32_t)(now - last_status) >= 1000u) {
            publish_status();
            last_status = now;
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(UI_PERIOD_MS));
    }
}

static void print_serial_line(const char *text)
{
    xSemaphoreTake(s_output_lock, portMAX_DELAY);
    fputs(text, stdout);
    fflush(stdout);
    xSemaphoreGive(s_output_lock);
}

static void handle_pet_action(companion_pet_action_t action, const char *name)
{
    companion_pet_action_result_t result = companion_model_pet_action(action);
    char ack[96];
    snprintf(ack, sizeof(ack), "pet %s: %s\n", name,
             companion_pet_action_result_name(result));
    print_serial_line(ack);
    publish_status();
}

static void print_behavior_status(void)
{
    companion_behavior_t *behavior = companion_ui_behavior();
    if (!behavior) {
        print_serial_line("behavior unavailable\n");
        return;
    }
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
    companion_behavior_view_t view = companion_behavior_view(behavior, now_ms);
    char line[256];
    snprintf(line, sizeof(line),
             "behavior %s needs approach=%u return=%u autonomy=%u comfort=%u boredom=%u "
             "event=%s gift=%d\n",
             companion_behavior_name((companion_behavior_id_t)view.id),
             behavior->approach, behavior->return_home, behavior->autonomy,
             behavior->comfort, behavior->boredom,
             companion_behavior_event_name(view.event), view.gift ? 1 : 0);
    print_serial_line(line);

    line[0] = '\0';
    size_t used = 0;
    for (uint8_t kind = 0; kind < COMPANION_MEMORY_COUNT; kind++) {
        uint8_t weight = companion_behavior_memory_weight(
            behavior, (companion_behavior_memory_kind_t)kind);
        if (weight == 0) continue;
        int written = snprintf(line + used, sizeof(line) - used, "%s%s:%u",
                               used ? " " : "memory ",
                               companion_behavior_memory_name(
                                   (companion_behavior_memory_kind_t)kind),
                               weight);
        if (written <= 0 || (size_t)written >= sizeof(line) - used) break;
        used += (size_t)written;
    }
    if (used == 0) snprintf(line, sizeof(line), "memory empty");
    print_serial_line(line);
    print_serial_line("\n");
}

/*
 * `mood` is the tuning view for the three need-lines (GROWTH_COMPLEXITY_PLAN 3.1
 * and 3.3). Unlike `behavior` it also prints the effective proximity threshold,
 * so the bond multiplier can be watched while it changes.
 */
static void print_mood_status(void)
{
    companion_behavior_t *behavior = companion_ui_behavior();
    if (!behavior) {
        print_serial_line("mood unavailable\n");
        return;
    }
    companion_state_t state;
    companion_model_snapshot(&state);
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
    bool time_valid = companion_network_time_valid();
    int64_t now_epoch = time_valid ? (int64_t)time(NULL) : 0;
    uint32_t threshold = companion_pet_proximity_threshold_seconds(&state.pet);
    uint8_t salience = companion_pet_approach_salience(&state.pet, time_valid, now_epoch);
    uint64_t elapsed = (time_valid && now_epoch > state.pet.last_interaction_epoch &&
                        state.pet.last_interaction_epoch > 0)
        ? (uint64_t)(now_epoch - state.pet.last_interaction_epoch) : 0u;

    char line[256];
    snprintf(line, sizeof(line),
             "mood approach=%u return=%u autonomy=%u bond=%u threshold=%lus "
             "elapsed=%llus salience=%u lonely=%d\n",
             behavior->approach, behavior->return_home, behavior->autonomy,
             state.pet.bond, (unsigned long)threshold,
             (unsigned long long)elapsed, salience,
             companion_pet_is_lonely(&state.pet, time_valid, now_epoch) ? 1 : 0);
    print_serial_line(line);

    /* Live behavior view, so tuning does not need a second command. */
    companion_behavior_view_t view = companion_behavior_view(behavior, now_ms);
    snprintf(line, sizeof(line),
             "mood behavior=%s event=%s gift=%d director=%s budget=%u today=%s\n",
             companion_behavior_name((companion_behavior_id_t)view.id),
             companion_behavior_event_name(view.event), view.gift ? 1 : 0,
             companion_director_phase_name(behavior->director.phase),
             behavior->director.budget,
             companion_director_event_name(companion_behavior_today_event(behavior)));
    print_serial_line(line);
}

/* USB serial: same effects as the settings page, persisted to NVS. */
static void handle_serial_command(const char *line)
{
    companion_serial_result_t result;
    companion_serial_parse(line, &result);
    switch (result.command) {
    case COMPANION_SERIAL_CMD_UNKNOWN:
        break;
    case COMPANION_SERIAL_CMD_INVALID:
        print_serial_line("error: usage: goal <1-99> | focus [continuous] | companion | standby | feed | medicine | play | clean | time <epoch> | acc <auto|none|glasses|chef|nightcap|bow|crown|shades> | schedule <wake> <sleep> | weather <auto|clear|cloudy|rain|snow> | status | behavior | mood | event <1-8> | token\n");
        break;
    case COMPANION_SERIAL_CMD_TOKEN: {
        companion_config_t current;
        if (companion_config_get(&current) == ESP_OK) {
            char ack[128];
            snprintf(ack, sizeof(ack), "Admin token: %s\n", current.admin_token);
            print_serial_line(ack);
        }
        break;
    }
    case COMPANION_SERIAL_CMD_STATUS:
        publish_status();
        break;
    case COMPANION_SERIAL_CMD_BEHAVIOR:
        print_behavior_status();
        break;
    case COMPANION_SERIAL_CMD_MOOD:
        print_mood_status();
        break;
    case COMPANION_SERIAL_CMD_EVENT: {
        companion_behavior_t *behavior = companion_ui_behavior();
        if (!behavior) {
            print_serial_line("error: behavior unavailable\n");
            break;
        }
        companion_director_force(&behavior->director, result.event,
                                 (uint32_t)(esp_timer_get_time() / 1000));
        char ack[64];
        snprintf(ack, sizeof(ack), "event %u: %s\n", result.event,
                 companion_director_event_name(result.event));
        print_serial_line(ack);
        break;
    }
    case COMPANION_SERIAL_CMD_GOAL: {
        esp_err_t err = companion_config_set_daily_goal((uint8_t)result.goal);
        if (err != ESP_OK) {
            char ack[96];
            snprintf(ack, sizeof(ack), "error: goal save failed: %s\n", esp_err_to_name(err));
            print_serial_line(ack);
            break;
        }
        companion_model_set_daily_goal(result.goal);
        char ack[32];
        snprintf(ack, sizeof(ack), "goal %lu saved\n", (unsigned long)result.goal);
        print_serial_line(ack);
        publish_status();
        break;
    }
    case COMPANION_SERIAL_CMD_FOCUS:
        companion_model_start_focus(result.continuous);
        print_serial_line(result.continuous ? "continuous focus started\n" : "focus started\n");
        publish_status();
        break;
    case COMPANION_SERIAL_CMD_COMPANION:
        companion_model_enter_companion();
        print_serial_line("companion mode active\n");
        publish_status();
        break;
    case COMPANION_SERIAL_CMD_STANDBY:
        companion_model_standby_until_morning();
        print_serial_line("standby until next 08:00\n");
        publish_status();
        break;
    case COMPANION_SERIAL_CMD_FEED:
        handle_pet_action(COMPANION_PET_ACTION_FEED, "feed");
        break;
    case COMPANION_SERIAL_CMD_MEDICINE:
        handle_pet_action(COMPANION_PET_ACTION_MEDICINE, "medicine");
        break;
    case COMPANION_SERIAL_CMD_PLAY:
        handle_pet_action(COMPANION_PET_ACTION_PLAY, "play");
        break;
    case COMPANION_SERIAL_CMD_CLEAN:
        handle_pet_action(COMPANION_PET_ACTION_CLEAN, "clean");
        break;
    case COMPANION_SERIAL_CMD_TIME:
        companion_network_set_manual_time(result.epoch);
        companion_model_set_time(true);
        print_serial_line("time synced\n");
        publish_status();
        break;
    case COMPANION_SERIAL_CMD_ACC: {
        esp_err_t err = companion_config_set_accessory(result.accessory);
        if (err != ESP_OK) {
            print_serial_line("error: accessory save failed\n");
            break;
        }
        companion_model_set_accessory(result.accessory);
        print_serial_line("accessory saved\n");
        publish_status();
        break;
    }
    case COMPANION_SERIAL_CMD_SCHEDULE: {
        esp_err_t err = companion_config_set_schedule(result.wake_hour, result.sleep_hour);
        if (err != ESP_OK) {
            print_serial_line("error: schedule save failed\n");
            break;
        }
        companion_schedule_set_hours(result.wake_hour, result.sleep_hour);
        char ack[64];
        snprintf(ack, sizeof(ack), "schedule %02u:00-%02u:00 saved\n",
                 result.wake_hour, result.sleep_hour);
        print_serial_line(ack);
        publish_status();
        break;
    }
    case COMPANION_SERIAL_CMD_WEATHER: {
        static const char *const k_wname[5] = {"auto", "clear", "cloudy", "rain", "snow"};
        companion_model_set_weather_override(result.weather_mode);
        char ack[48];
        snprintf(ack, sizeof(ack), "weather %s active\n", k_wname[result.weather_mode % 5u]);
        print_serial_line(ack);
        publish_status();
        break;
    }
    case COMPANION_SERIAL_CMD_RESET_PET:
        companion_model_reset_pet();
        save_current_state();
        print_serial_line("pet reset to baby\n");
        publish_status();
        break;
    }
}

void app_main(void)
{
    s_output_lock = xSemaphoreCreateMutex();
    if (!s_output_lock) return;
    setenv("TZ", CONFIG_COMPANION_TIMEZONE, 1);
    tzset();

    esp_err_t err = companion_config_init();
    if (err != ESP_OK) ESP_LOGW(TAG, "config unavailable: %s", esp_err_to_name(err));
    companion_config_t config;
    uint8_t brightness = 75;
    uint32_t daily_goal = COMPANION_DAILY_GOAL_DEFAULT;
    uint8_t accessory = 0;
    if (companion_config_get(&config) == ESP_OK) {
        brightness = config.brightness;
        if (config.daily_goal) daily_goal = config.daily_goal;
        accessory = config.accessory;
        companion_schedule_set_hours(config.wake_hour, config.sleep_hour);
        lcd_init();
        lcd_set_brightness(brightness);
    } else {
        lcd_init();
    }

    companion_timer_reset(&s_boot_timer);
    memset(&s_boot_record, 0, sizeof(s_boot_record));
    err = companion_store_load_timer(&s_boot_record);
    if (err == ESP_OK && s_boot_record.valid &&
        s_boot_record.focus_seconds == s_boot_timer.focus_seconds &&
        s_boot_record.break_seconds == s_boot_timer.break_seconds &&
        s_boot_record.celebrate_seconds == s_boot_timer.celebrate_seconds) {
        companion_timer_restore(&s_boot_timer, (companion_phase_t)s_boot_record.phase,
                                s_boot_record.remaining_seconds, s_boot_record.completed_sessions);
    } else {
        s_boot_record.valid = false;
        s_boot_record.saved_epoch = 0;
        s_boot_record.standby_until_epoch = 0;
        s_boot_record.day_key = 0;
        s_boot_record.work_hours_override = false;
    }
    prepare_boot_pet();
    s_restore_pending = true;
    companion_model_init(&s_boot_timer);
    companion_model_set_configured_brightness(brightness);
    companion_model_set_accessory(accessory);
    companion_model_load_schedule(s_boot_record.day_key, s_boot_record.standby_until_epoch,
                                  s_boot_record.work_hours_override);
    companion_model_load_progress(daily_goal, s_boot_record.streak, s_boot_record.goal_met_today,
                                  s_boot_record.missed_day);
    companion_model_load_pet(&s_boot_pet_record.pet);
    if (deskpal_assets_init() != ESP_OK) {
        ESP_LOGW(TAG, "assets partition unavailable; UI will run without sprites");
    }
    companion_ui_init();
    companion_behavior_t *behavior = companion_ui_behavior();
    if (behavior) {
        if (behavior_store_load(behavior) != ESP_OK) {
            /* First boot or no saved memory: start with an empty ring. */
        }
        s_behavior_saved_revision = behavior->memory_revision;
    }
    pad_ota_init();

    TaskHandle_t ui_handle = NULL;
    TaskHandle_t service_handle = NULL;
    if (xTaskCreate(ui_task, "deskpal_ui", 8192, NULL, 5, &ui_handle) != pdPASS) {
        ESP_LOGE(TAG, "UI task create failed");
        return;
    }
    if (xTaskCreate(service_task, "deskpal_service", 8192, NULL, 3, &service_handle) != pdPASS) {
        ESP_LOGE(TAG, "service task create failed");
        vTaskDelete(ui_handle);
        return;
    }
    /* BLE controller must come up before Wi-Fi so the coex adapter is ready. */
    deskpal_ble_start();
    companion_network_init();
    companion_weather_start();

    printf("\n=== Time-Tangerine v3 ===\n");
    printf("Living desktop pet with an auxiliary focus/break timer; no physical controls.\n\n");
    fflush(stdout);

    char command[COMPANION_SERIAL_LINE_MAX];
    size_t command_length = 0;
    for (;;) {
        char chunk[64];
        ssize_t count = read(STDIN_FILENO, chunk, sizeof(chunk));
        if (count <= 0) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        for (ssize_t i = 0; i < count; i++) {
            if (chunk[i] == '\n' || chunk[i] == '\r') {
                command[command_length] = '\0';
                handle_serial_command(command);
                command_length = 0;
            } else if (command_length < sizeof(command) - 1) {
                command[command_length++] = chunk[i];
            } else {
                command_length = 0;
            }
        }
        fflush(stdout);
    }
}
