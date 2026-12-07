#pragma once

#include <stdbool.h>
#include <stdint.h>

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
    uint32_t elapsed_ms;
    uint32_t duration_ms;
    int8_t direction;       /* -1 / 0 / +1 */
    uint8_t progress_pct;
} companion_behavior_view_t;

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
    uint32_t started_ms;
    uint32_t duration_ms;
    uint32_t next_eval_ms;
    uint32_t last_need_ms;
    uint32_t cooldown_until[COMPANION_BEHAVIOR_COUNT];
    int8_t mood_noise;
    uint32_t rng;
} companion_behavior_t;

void companion_behavior_init(companion_behavior_t *behavior, uint32_t seed);
void companion_behavior_tick(companion_behavior_t *behavior,
                             const companion_state_t *state,
                             uint32_t now_ms);
companion_behavior_view_t companion_behavior_view(const companion_behavior_t *behavior,
                                                   uint32_t now_ms);
const char *companion_behavior_name(companion_behavior_id_t id);

#ifdef __cplusplus
}
#endif
