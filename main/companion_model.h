#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "companion_pet.h"
#include "companion_timer.h"
#include "companion_progress.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Transient HUD notices, ordered by priority (higher wins). */
typedef enum {
    COMPANION_NOTICE_NONE = 0,
    COMPANION_NOTICE_REUNION,         /* MISSED YOU! */
    COMPANION_NOTICE_FOCUS_REWARD,    /* +20XP +1FOOD */
    COMPANION_NOTICE_FOCUS_WARMTH,    /* WARM LIGHT! */
    COMPANION_NOTICE_FOCUS_BONUS,     /* +25XP BONUS! */
    COMPANION_NOTICE_MEDICINE_REWARD, /* +1 MEDICINE */
    COMPANION_NOTICE_BOND_UP,         /* BOND UP! */
    COMPANION_NOTICE_CURED,           /* CURED! */
    COMPANION_NOTICE_GOAL_MET,        /* GOAL MET! */
    COMPANION_NOTICE_LEVEL_UP,        /* EVOLVED! */
} companion_notice_t;

typedef enum {
    COMPANION_WEATHER_CLEAR = 0,
    COMPANION_WEATHER_CLOUDY,
    COMPANION_WEATHER_RAIN,
    COMPANION_WEATHER_SNOW,
} companion_weather_t;

typedef struct {
    companion_phase_t phase;
    uint32_t remaining_seconds;
    uint32_t total_seconds;
    uint32_t completed_sessions; /* today's completed focus rounds */
    uint32_t daily_goal;         /* today's goal; completed may exceed it */
    uint32_t streak;             /* consecutive local days the goal was met */
    bool online;
    bool time_valid;
    bool standby;
    bool continuous_focus;
    bool work_hours_override;
    bool missed_day;             /* legacy goal statistic; not pet sickness */
    int32_t day_key;
    int64_t standby_until_epoch;
    companion_vitality_t vitality; /* derived from the pet: full / hungry / sick */
    bool lonely;
    bool energetic;
    companion_pet_t pet;
    companion_pet_action_t pet_action;
    companion_pet_action_result_t pet_action_result;
    uint8_t pet_action_seconds;
    companion_notice_t notice;
    uint8_t notice_seconds;
    uint8_t accessory; /* 0=auto, 1=none, 2=glasses, 3=chef, 4=nightcap, 5=bow, 6=crown, 7=shades */
    companion_weather_t weather; /* effective weather (override wins over live feed) */
    int8_t weather_temp_c;       /* -128 when unknown */
    bool weather_valid;          /* true when live weather is fresh or override active */
    uint8_t weather_override;    /* 0=auto, 1=clear, 2=cloudy, 3=rain, 4=snow */
    char clock[9];
    char date[16];
} companion_state_t;

typedef struct {
    companion_phase_t phase;
    uint32_t remaining_seconds;
    uint32_t completed_sessions;
    int32_t day_key;
    int64_t standby_until_epoch;
    bool work_hours_override;
    bool standby;
    uint32_t streak;
    bool goal_met_today;
    bool missed_day;
    companion_pet_t pet;
} companion_persist_snapshot_t;

void companion_model_init(const companion_timer_t *timer);
bool companion_model_tick(uint32_t elapsed_seconds);
void companion_model_restore(const companion_timer_t *timer);
void companion_model_apply_boot_policy(bool time_valid, int64_t now_epoch, int64_t saved_epoch);
void companion_model_set_network(bool online);
void companion_model_set_time(bool valid);
void companion_model_snapshot(companion_state_t *out);
void companion_model_persist_snapshot(companion_persist_snapshot_t *out);
void companion_model_load_schedule(int32_t day_key, int64_t standby_until_epoch,
                                   bool work_hours_override);
void companion_model_load_progress(uint32_t daily_goal, uint32_t streak, bool goal_met_today,
                                   bool missed_day);
void companion_model_load_pet(const companion_pet_t *pet);
companion_pet_action_result_t companion_model_pet_action(companion_pet_action_t action);
void companion_model_set_daily_goal(uint32_t daily_goal);
void companion_model_set_accessory(uint8_t accessory);
void companion_model_set_weather(companion_weather_t weather, int8_t temp_c, bool valid);
void companion_model_set_weather_override(uint8_t mode);
void companion_model_reset_pet(void);
bool companion_model_start_legacy(void);
void companion_model_start_focus(bool continuous);
void companion_model_start_fresh_focus(void);
void companion_model_enter_companion(void);
void companion_model_standby_until_morning(void);
void companion_model_set_configured_brightness(uint8_t brightness);
bool companion_model_brightness_changed(uint8_t *out_percent);
bool companion_model_persist_requested(void);

#ifdef __cplusplus
}
#endif
