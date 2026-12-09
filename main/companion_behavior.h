#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "companion_director.h"
#include "companion_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Semantic behavior intents. The renderer maps these to existing sprites;
 * the behavior layer never knows about LCD coordinates or UI layout. */
typedef enum {
    COMPANION_BEHAVIOR_SETTLE = 0,
    COMPANION_BEHAVIOR_LOOK_AT_USER,
    COMPANION_BEHAVIOR_WINDOW_WATCH,
    COMPANION_BEHAVIOR_PEEK,
    COMPANION_BEHAVIOR_WANDER,
    COMPANION_BEHAVIOR_SELF_PLAY,
    COMPANION_BEHAVIOR_NAP,
    COMPANION_BEHAVIOR_YAWN,
    COMPANION_BEHAVIOR_GROOM,
    COMPANION_BEHAVIOR_SILL_INSPECT,
    COMPANION_BEHAVIOR_SNACK_LOOK,
    COMPANION_BEHAVIOR_WEATHER_WATCH,
    COMPANION_BEHAVIOR_PERSONALITY_RITUAL,
    COMPANION_BEHAVIOR_RETURN_TO_SAFE,
    COMPANION_BEHAVIOR_REACT_TO_CARE,
    COMPANION_BEHAVIOR_REVERSE_CARE,
    COMPANION_BEHAVIOR_POT_CURIOUS,
    COMPANION_BEHAVIOR_COUNT,
} companion_behavior_id_t;

typedef struct {
    uint8_t id;             /* companion_behavior_id_t */
    uint8_t event;          /* companion_behavior_event_t */
    bool gift;
    uint32_t elapsed_ms;
    uint32_t duration_ms;
    int8_t direction;       /* -1 / 0 / +1 */
    uint8_t progress_pct;
} companion_behavior_view_t;

typedef enum {
    COMPANION_BEHAVIOR_EVENT_NONE = 0,
    COMPANION_BEHAVIOR_EVENT_REST_SOON,
    COMPANION_BEHAVIOR_EVENT_FOR_YOU,
    COMPANION_BEHAVIOR_EVENT_WELCOME_HOME,
} companion_behavior_event_t;

typedef enum {
    COMPANION_MEMORY_NONE = 0,
    COMPANION_MEMORY_FEED,
    COMPANION_MEMORY_PLAY,
    COMPANION_MEMORY_CLEAN,
    COMPANION_MEMORY_MEDICINE,
    COMPANION_MEMORY_FOCUS_DONE,
    COMPANION_MEMORY_REUNION,
    COMPANION_MEMORY_LEVEL_UP,
    COMPANION_MEMORY_SICK,
    COMPANION_MEMORY_CURED,
    COMPANION_MEMORY_RAIN,
    COMPANION_MEMORY_SNOW,
    COMPANION_MEMORY_COUNT,
} companion_behavior_memory_kind_t;

typedef struct {
    uint8_t kind;
    uint8_t weight;
    int32_t day;
} companion_behavior_memory_entry_t;

typedef struct {
    /* Internal drives, 0..100. Never shown as UI stats. */
    uint8_t approach;       /* wants to be near the user / glass */
    uint8_t return_home;    /* wants to retreat to a safe center */
    uint8_t autonomy;       /* wants to explore / play alone */
    uint8_t comfort;        /* derived safety/comfort */
    uint8_t boredom;        /* monotony accumulation */

    uint8_t current;        /* companion_behavior_id_t */
    uint8_t last_action_sec;
    int8_t direction;
    bool react_pending;
    bool initialized;
    bool last_sick;
    uint8_t last_phase;
    uint8_t last_weather;
    uint8_t last_notice;
    uint8_t event;
    uint32_t event_until_ms;
    uint32_t gift_until_ms;
    uint32_t focus_end_ms;
    int32_t rest_soon_day;
    uint32_t started_ms;
    uint32_t duration_ms;
    uint32_t next_eval_ms;
    uint32_t last_need_ms;
    uint32_t cooldown_until[COMPANION_BEHAVIOR_COUNT];
    int8_t mood_noise;
    uint32_t rng;
    companion_behavior_memory_entry_t memory[8];
    uint8_t memory_head;
    int32_t memory_day;
    uint32_t memory_revision;

    /* Window-world event director (GROWTH_COMPLEXITY_PLAN.md 3.5). */
    companion_director_t director;
    uint8_t event_id;   /* companion_director_event_t fired today, 0 = none */
} companion_behavior_t;

void companion_behavior_init(companion_behavior_t *behavior, uint32_t seed);
void companion_behavior_tick(companion_behavior_t *behavior,
                             const companion_state_t *state,
                             uint32_t now_ms);
companion_behavior_view_t companion_behavior_view(const companion_behavior_t *behavior,
                                                   uint32_t now_ms);
uint8_t companion_behavior_memory_weight(const companion_behavior_t *behavior,
                                          companion_behavior_memory_kind_t kind);
/* Today's director event id (0 = none), used by the UI and the web journal. */
uint8_t companion_behavior_today_event(const companion_behavior_t *behavior);
const char *companion_behavior_name(companion_behavior_id_t id);
const char *companion_behavior_event_name(uint8_t event);
const char *companion_behavior_memory_name(companion_behavior_memory_kind_t kind);

#ifdef __cplusplus
}
#endif
