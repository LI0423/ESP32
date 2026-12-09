#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "companion_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Event director for the "window world" (GROWTH_COMPLEXITY_PLAN.md 3.5).
 *
 * Structured unpredictability, not a card pool: a daily drama budget, a
 * calm/stirring/after phase cycle with a forced fallback, an adapt term, and
 * newbie protection. Weather from state->weather weights the sampling.
 *
 * Everything here is pure integer logic with a seedable RNG, so the whole
 * scheduler is host-testable and reproducible.
 */

typedef enum {
    COMPANION_EVENT_NONE = 0,
    COMPANION_EVENT_BUTTERFLY,  /* 1: something flew past the window */
    COMPANION_EVENT_SPILL,      /* 2: knocked the water bowl over     */
    COMPANION_EVENT_THUNDER,    /* 3: startled awake by thunder        */
    COMPANION_EVENT_LEAF_GIFT,  /* 4: found a nice leaf                */
    COMPANION_EVENT_SLEEPY_DAY, /* 5: a bit listless today             */
    COMPANION_EVENT_PLAY_TIME,  /* 6: suddenly wants to play           */
    COMPANION_EVENT_DREAMT,     /* 7: dreamt about you                 */
    COMPANION_EVENT_TIDYING,    /* 8: rearranged the sill              */
    COMPANION_EVENT_COUNT,
} companion_director_event_t;

typedef enum {
    COMPANION_DIRECTOR_PHASE_CALM = 0,     /* quiet day  */
    COMPANION_DIRECTOR_PHASE_STIRRING,     /* something happens */
    COMPANION_DIRECTOR_PHASE_AFTER,        /* afterglow  */
} companion_director_phase_t;

/* Perturbation an event applies to the three need lines, in points 0..100. */
typedef struct {
    int8_t approach;
    int8_t return_home;
    int8_t autonomy;
} companion_director_effect_t;

typedef struct {
    int32_t day;            /* local day this state belongs to */
    int32_t last_event_day; /* day the last event fired on */
    uint8_t budget;         /* drama points left today */
    uint8_t phase;          /* companion_director_phase_t */
    uint8_t phase_days;     /* days spent in the current phase */
    uint8_t calm_run;       /* consecutive calm days, drives the fallback */
    int8_t adapt;           /* -1..+3 event-frequency adaptation */
    uint8_t good_streak;    /* consecutive well-cared days */
    uint8_t idle_streak;    /* consecutive neglected days */
    uint8_t active_event;   /* companion_director_event_t currently showing */
    uint32_t active_until_ms;
    uint8_t event_count;    /* events fired today */
    uint8_t target_hour;    /* hour the day's event is scheduled for */
    bool enabled;           /* kill switch: one-off event pool off */
    bool initialized;
    uint32_t rng;
} companion_director_t;

void companion_director_init(companion_director_t *d, uint32_t seed);

/*
 * Advance the director. Fires at most one event per day, releases it only while
 * the phase is STIRRING and the scheduled hour has passed. Sets active_event
 * and returns it (COMPANION_EVENT_NONE when nothing new fired this tick).
 */
companion_director_event_t companion_director_tick(companion_director_t *d,
                                                   const companion_state_t *state,
                                                   uint32_t now_ms);

/* Serial `event <1-8>` hook. Ignores out-of-range values. */
void companion_director_force(companion_director_t *d, uint8_t event, uint32_t now_ms);

/* Current display event, or COMPANION_EVENT_NONE after it expires. */
uint8_t companion_director_active(const companion_director_t *d, uint32_t now_ms);

companion_director_effect_t companion_director_effect(uint8_t event);

/* Daily drama budget for a growth stage (companion_pet_stage_t). */
uint8_t companion_director_budget_for_stage(uint8_t stage);

/* Short on-screen ASCII label (<= 14 chars) and a lowercase machine name. */
const char *companion_director_event_label(uint8_t event);
const char *companion_director_event_name(uint8_t event);
const char *companion_director_phase_name(uint8_t phase);

#ifdef __cplusplus
}
#endif
