#include "companion_director.h"

#include <stddef.h>
#include <string.h>

#include "companion_pet.h"

/* Events stay on screen long enough to be glanced at, then leave the afterglow. */
#define DIRECTOR_EVENT_VISIBLE_MS (12u * 1000u)

/* Newbie protection: the first days only produce pleasant events. */
#define DIRECTOR_NEWBIE_DAYS 3

/* Daily fire window: the event is scheduled inside [start, end). */
#define DIRECTOR_WINDOW_START_HOUR 11u
#define DIRECTOR_WINDOW_END_HOUR 21u

/* Fallback: this many consecutive quiet days forces a stirring day. */
#define DIRECTOR_CALM_FALLBACK_DAYS 3u

#define DIRECTOR_ADAPT_MAX 3
#define DIRECTOR_ADAPT_MIN (-1)

/* Phase lengths in days; a phase advances after a full day has elapsed. */
#define DIRECTOR_STIRRING_DAYS 1u
#define DIRECTOR_CALM_DAYS 2u
#define DIRECTOR_AFTER_DAYS 1u

static uint32_t xs32(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static uint32_t rand_between(companion_director_t *d, uint32_t lo, uint32_t hi)
{
    if (hi <= lo) return lo;
    return lo + (xs32(&d->rng) % (hi - lo + 1u));
}

/*
 * Parse "HH:MM" from state->clock, or -1 when the clock is not usable.
 * companion_model.c formats this with strftime("%H:%M") and writes "--:--" when
 * the time is invalid, but the dash test also guards against any future change.
 */
static int parse_hour(const companion_state_t *state)
{
    if (!state || !state->time_valid) return -1;
    char tens = state->clock[0];
    char ones = state->clock[1];
    if (tens < '0' || tens > '9' || ones < '0' || ones > '9') return -1;
    int hour = (tens - '0') * 10 + (ones - '0');
    return hour < 24 ? hour : -1;
}

uint8_t companion_director_budget_for_stage(uint8_t stage)
{
    switch ((companion_pet_stage_t)stage) {
    case COMPANION_PET_STAGE_BABY:   return 0;
    case COMPANION_PET_STAGE_CHILD:  return 30;
    case COMPANION_PET_STAGE_TEEN:   return 60;
    case COMPANION_PET_STAGE_ADULT:  return 50;
    default:                         return 40; /* GOLDEN */
    }
}

companion_director_effect_t companion_director_effect(uint8_t event)
{
    companion_director_effect_t effect = {0, 0, 0};
    switch ((companion_director_event_t)event) {
    case COMPANION_EVENT_BUTTERFLY:  effect.approach = 20;  break;
    case COMPANION_EVENT_SPILL:      effect.autonomy = -10; break;
    case COMPANION_EVENT_THUNDER:    effect.return_home = 25; break;
    case COMPANION_EVENT_LEAF_GIFT:  effect.approach = 18;  break;
    case COMPANION_EVENT_SLEEPY_DAY: effect.autonomy = 10; effect.approach = -8; break;
    case COMPANION_EVENT_PLAY_TIME:  effect.autonomy = 20;  break;
    case COMPANION_EVENT_DREAMT:     effect.approach = 30;  break;
    case COMPANION_EVENT_TIDYING:    effect.autonomy = 12;  break;
    default: break;
    }
    return effect;
}

/* Event cost in drama points. Cheap everyday beats, pricier "big" ones. */
static uint8_t event_cost(uint8_t event)
{
    switch ((companion_director_event_t)event) {
    case COMPANION_EVENT_SPILL:      return 15;
    case COMPANION_EVENT_THUNDER:    return 25;
    case COMPANION_EVENT_DREAMT:     return 20;
    case COMPANION_EVENT_SLEEPY_DAY: return 20;
    default:                         return 10;
    }
}

/* Base sampling weight before weather and phase modulation. */
static uint16_t event_weight(uint8_t event)
{
    switch ((companion_director_event_t)event) {
    case COMPANION_EVENT_BUTTERFLY:  return 10;
    case COMPANION_EVENT_SPILL:      return 4;
    case COMPANION_EVENT_THUNDER:    return 4;
    case COMPANION_EVENT_LEAF_GIFT:  return 10;
    case COMPANION_EVENT_SLEEPY_DAY: return 6;
    case COMPANION_EVENT_PLAY_TIME:  return 10;
    case COMPANION_EVENT_DREAMT:     return 8;
    case COMPANION_EVENT_TIDYING:    return 8;
    default:                         return 0;
    }
}

static bool event_is_kind(uint8_t event)
{
    /* The "gentle" half: nothing that could read as a penalty. */
    return event == COMPANION_EVENT_BUTTERFLY || event == COMPANION_EVENT_LEAF_GIFT ||
           event == COMPANION_EVENT_PLAY_TIME || event == COMPANION_EVENT_DREAMT ||
           event == COMPANION_EVENT_TIDYING;
}

/* Weather co-timing weights (GROWTH_COMPLEXITY_PLAN.md 3.5). */
static uint32_t weather_multiplier(uint8_t weather, uint8_t event)
{
    if (weather == (uint8_t)COMPANION_WEATHER_RAIN) {
        if (event == COMPANION_EVENT_THUNDER || event == COMPANION_EVENT_SPILL) return 3;
    } else if (weather == (uint8_t)COMPANION_WEATHER_SNOW) {
        if (event == COMPANION_EVENT_DREAMT || event == COMPANION_EVENT_SLEEPY_DAY) return 2;
    } else if (weather == (uint8_t)COMPANION_WEATHER_CLEAR) {
        if (event == COMPANION_EVENT_BUTTERFLY || event == COMPANION_EVENT_LEAF_GIFT) return 2;
    }
    return 1;
}

static void roll_day(companion_director_t *d, const companion_state_t *state)
{
    if (state->day_key <= 0 || state->day_key == d->day) return;
    d->day = state->day_key;
    d->event_count = 0;
    d->active_event = COMPANION_EVENT_NONE;
    d->active_until_ms = 0;
    d->budget = companion_director_budget_for_stage(state->pet.stage);
    d->target_hour = (uint8_t)rand_between(d, DIRECTOR_WINDOW_START_HOUR,
                                          DIRECTOR_WINDOW_END_HOUR - 1u);

    /* Adapt: care quality only changes how talkative the pet is. It never
     * touches a stat and never manufactures a loss (Zero Guilt). */
    bool cared = state->pet.food > 0 && !state->pet.sick;
    if (cared) {
        if (d->good_streak < 255u) d->good_streak++;
        d->idle_streak = 0;
    } else {
        if (d->idle_streak < 255u) d->idle_streak++;
        d->good_streak = 0;
    }
    if (d->good_streak >= 3u && d->adapt < DIRECTOR_ADAPT_MAX) {
        d->adapt++;
        d->good_streak = 0;
    } else if (d->idle_streak >= 3u && d->adapt > DIRECTOR_ADAPT_MIN) {
        d->adapt--;
        d->idle_streak = 0;
    }

    /*
     * Advance the calm/stirring/after cycle. A phase is spent for its full
     * length first, then handed over: with STIRRING 1 / AFTER 1 / CALM 2 the
     * pattern is S, A, C, C, S, A, C, C - i.e. roughly one event every four
     * days, and never two stirring days back to back (L7: resist the urge to
     * show everything at once).
     */
    uint8_t length = d->phase == (uint8_t)COMPANION_DIRECTOR_PHASE_STIRRING
                         ? DIRECTOR_STIRRING_DAYS
                         : (d->phase == (uint8_t)COMPANION_DIRECTOR_PHASE_AFTER
                                ? DIRECTOR_AFTER_DAYS
                                : DIRECTOR_CALM_DAYS);
    if (d->phase_days >= length) {
        d->phase_days = 0;
        if (d->phase == (uint8_t)COMPANION_DIRECTOR_PHASE_STIRRING) {
            d->phase = (uint8_t)COMPANION_DIRECTOR_PHASE_AFTER;
        } else if (d->phase == (uint8_t)COMPANION_DIRECTOR_PHASE_AFTER) {
            d->phase = (uint8_t)COMPANION_DIRECTOR_PHASE_CALM;
        } else {
            d->phase = (uint8_t)COMPANION_DIRECTOR_PHASE_STIRRING;
        }
    }
    if (d->phase_days < 255u) d->phase_days++;

    /* Fallback (L8): too many quiet days in a row forces a stirring day. */
    if (d->phase == (uint8_t)COMPANION_DIRECTOR_PHASE_CALM) {
        if (d->calm_run < 255u) d->calm_run++;
        if (d->calm_run >= DIRECTOR_CALM_FALLBACK_DAYS) {
            d->phase = (uint8_t)COMPANION_DIRECTOR_PHASE_STIRRING;
            d->phase_days = 1;
            d->calm_run = 0;
        }
    } else {
        d->calm_run = 0;
    }
}

/* Sample one event; returns COMPANION_EVENT_NONE when nothing is affordable. */
static uint8_t sample_event(companion_director_t *d, const companion_state_t *state)
{
    /* Newbie protection: the first DIRECTOR_NEWBIE_DAYS of the relationship
     * only produce gentle events. */
    bool newbie = state->pet.age_days < DIRECTOR_NEWBIE_DAYS;

    uint32_t total = 0;
    for (uint8_t e = COMPANION_EVENT_BUTTERFLY; e < COMPANION_EVENT_COUNT; e++) {
        if (newbie && !event_is_kind(e)) continue;
        if (event_cost(e) > d->budget) continue;
        total += (uint32_t)event_weight(e) * weather_multiplier((uint8_t)state->weather, e);
    }
    if (total == 0) return COMPANION_EVENT_NONE;

    uint32_t pick = xs32(&d->rng) % total;
    for (uint8_t e = COMPANION_EVENT_BUTTERFLY; e < COMPANION_EVENT_COUNT; e++) {
        if (newbie && !event_is_kind(e)) continue;
        if (event_cost(e) > d->budget) continue;
        uint32_t weight = (uint32_t)event_weight(e) *
                          weather_multiplier((uint8_t)state->weather, e);
        if (pick < weight) return e;
        pick -= weight;
    }
    return COMPANION_EVENT_NONE;
}

void companion_director_init(companion_director_t *d, uint32_t seed)
{
    if (!d) return;
    memset(d, 0, sizeof(*d));
    d->rng = seed ? seed : 0x9e3779b9u;
    d->phase = (uint8_t)COMPANION_DIRECTOR_PHASE_STIRRING;
    d->calm_run = 0;
    d->initialized = true;
}

companion_director_event_t companion_director_tick(companion_director_t *d,
                                                   const companion_state_t *state,
                                                   uint32_t now_ms)
{
    if (!d || !state) return COMPANION_EVENT_NONE;
    if (!d->initialized) companion_director_init(d, 0x9e3779b9u);
    if (!d->enabled) return COMPANION_EVENT_NONE;

    roll_day(d, state);
    if (d->day <= 0) return COMPANION_EVENT_NONE;

    /* One event per day, only while the day is stirring. */
    if (d->phase != (uint8_t)COMPANION_DIRECTOR_PHASE_STIRRING) return COMPANION_EVENT_NONE;
    if (d->event_count >= 1u) return COMPANION_EVENT_NONE;
    if (d->last_event_day == d->day) return COMPANION_EVENT_NONE;

    /* Never disturb focus mode or sleep: the pet is otherwise occupied. */
    if (state->phase != COMPANION_PHASE_COMPANION) return COMPANION_EVENT_NONE;

    /*
     * Fire once the scheduled hour has arrived, but only inside the day window.
     * The upper bound matters: a board that boots at 22:00 must not release an
     * event that was scheduled for 11:00, and the night belongs to sleep.
     */
    int hour = parse_hour(state);
    if (hour < 0) return COMPANION_EVENT_NONE;
    if (hour < (int)d->target_hour || hour >= (int)DIRECTOR_WINDOW_END_HOUR)
        return COMPANION_EVENT_NONE;
    if (d->budget == 0) return COMPANION_EVENT_NONE;

    uint8_t event = sample_event(d, state);
    if (event == COMPANION_EVENT_NONE) return COMPANION_EVENT_NONE;

    d->budget = event_cost(event) > d->budget ? 0u : (uint8_t)(d->budget - event_cost(event));
    d->event_count++;
    d->last_event_day = d->day;
    d->active_event = event;
    d->active_until_ms = now_ms + DIRECTOR_EVENT_VISIBLE_MS;
    return (companion_director_event_t)event;
}

void companion_director_force(companion_director_t *d, uint8_t event, uint32_t now_ms)
{
    if (!d || event < COMPANION_EVENT_BUTTERFLY || event >= COMPANION_EVENT_COUNT) return;
    if (!d->initialized) companion_director_init(d, 0x9e3779b9u);
    d->active_event = event;
    d->active_until_ms = now_ms + DIRECTOR_EVENT_VISIBLE_MS;
}

uint8_t companion_director_active(const companion_director_t *d, uint32_t now_ms)
{
    if (!d || d->active_event == COMPANION_EVENT_NONE) return COMPANION_EVENT_NONE;
    if ((int32_t)(d->active_until_ms - now_ms) <= 0) return COMPANION_EVENT_NONE;
    return d->active_event;
}

const char *companion_director_event_label(uint8_t event)
{
    switch ((companion_director_event_t)event) {
    case COMPANION_EVENT_BUTTERFLY:  return "BUTTERFLY!";
    case COMPANION_EVENT_SPILL:      return "SPLASH!";
    case COMPANION_EVENT_THUNDER:    return "THUNDER?";
    case COMPANION_EVENT_LEAF_GIFT:  return "LEAF GIFT";
    case COMPANION_EVENT_SLEEPY_DAY: return "SLEEPY DAY";
    case COMPANION_EVENT_PLAY_TIME:  return "PLAY TIME?";
    case COMPANION_EVENT_DREAMT:     return "DREAMT OF U";
    case COMPANION_EVENT_TIDYING:    return "TIDYING UP";
    default:                         return NULL;
    }
}

const char *companion_director_event_name(uint8_t event)
{
    switch ((companion_director_event_t)event) {
    case COMPANION_EVENT_BUTTERFLY:  return "butterfly";
    case COMPANION_EVENT_SPILL:      return "spill";
    case COMPANION_EVENT_THUNDER:    return "thunder";
    case COMPANION_EVENT_LEAF_GIFT:  return "leaf_gift";
    case COMPANION_EVENT_SLEEPY_DAY: return "sleepy_day";
    case COMPANION_EVENT_PLAY_TIME:  return "play_time";
    case COMPANION_EVENT_DREAMT:     return "dreamt";
    case COMPANION_EVENT_TIDYING:    return "tidying";
    default:                         return "none";
    }
}

const char *companion_director_phase_name(uint8_t phase)
{
    switch ((companion_director_phase_t)phase) {
    case COMPANION_DIRECTOR_PHASE_CALM:     return "calm";
    case COMPANION_DIRECTOR_PHASE_STIRRING: return "stirring";
    case COMPANION_DIRECTOR_PHASE_AFTER:    return "after";
    default:                                return "unknown";
    }
}
