#include "companion_behavior.h"

#include <stddef.h>
#include <string.h>

#include "companion_pet.h"

#define BEHAVIOR_MIN_SCORE 18

typedef struct {
    int hour;
    bool baby;
    bool child;
    bool teen;
    bool adult;
    bool golden;
    bool night;
    bool evening;
    bool morning;
    bool sunset;
    bool rain;
    bool snow;
    bool cozy;
    bool playful;
    bool study;
    bool cuddly;
    uint8_t satiety;
    uint8_t hygiene;
} behavior_context_t;

static uint32_t xs32(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x ? x : 0x9e3779b9u;
    return *state;
}

static uint32_t rand_between(companion_behavior_t *b, uint32_t lo, uint32_t hi)
{
    if (hi <= lo) return lo;
    return lo + xs32(&b->rng) % (hi - lo + 1u);
}

static void memory_decay_if_new_day(companion_behavior_t *b, const companion_state_t *state)
{
    if (!b || !state || state->day_key <= 0) return;
    if (b->memory_day == state->day_key) return;
    b->memory_day = state->day_key;
    for (size_t i = 0; i < sizeof(b->memory) / sizeof(b->memory[0]); i++) {
        if (b->memory[i].weight > 40u) b->memory[i].weight -= 40u;
        else b->memory[i].weight = 0u;
    }
    b->memory_revision++;
}

static void memory_note(companion_behavior_t *b, const companion_state_t *state,
                        companion_behavior_memory_kind_t kind)
{
    if (!b || !state || kind <= COMPANION_MEMORY_NONE || kind >= COMPANION_MEMORY_COUNT)
        return;
    memory_decay_if_new_day(b, state);
    for (size_t i = 0; i < sizeof(b->memory) / sizeof(b->memory[0]); i++) {
        if (b->memory[i].kind == (uint8_t)kind) {
            b->memory[i].weight = 100u;
            b->memory[i].day = state->day_key;
            b->memory_revision++;
            return;
        }
    }
    size_t slot = b->memory_head % (sizeof(b->memory) / sizeof(b->memory[0]));
    b->memory[slot].kind = (uint8_t)kind;
    b->memory[slot].weight = 100u;
    b->memory[slot].day = state->day_key;
    b->memory_head = (uint8_t)((slot + 1u) % (sizeof(b->memory) / sizeof(b->memory[0])));
    b->memory_revision++;
}

uint8_t companion_behavior_today_event(const companion_behavior_t *b)
{
    if (!b) return COMPANION_EVENT_NONE;
    return b->event_id;
}

uint8_t companion_behavior_memory_weight(const companion_behavior_t *b,
                                          companion_behavior_memory_kind_t kind)
{
    if (!b) return 0;
    uint8_t best = 0;
    for (size_t i = 0; i < sizeof(b->memory) / sizeof(b->memory[0]); i++) {
        if (b->memory[i].kind == (uint8_t)kind && b->memory[i].weight > best)
            best = b->memory[i].weight;
    }
    return best;
}

static void set_event(companion_behavior_t *b, companion_behavior_event_t event,
                      uint32_t now_ms, uint32_t duration_ms)
{
    if (!b) return;
    b->event = (uint8_t)event;
    b->event_until_ms = now_ms + duration_ms;
}

static void note_state_events(companion_behavior_t *b, const companion_state_t *state,
                              uint32_t now_ms)
{
    if (!b || !state) return;
    memory_decay_if_new_day(b, state);

    if (state->phase == COMPANION_PHASE_CELEBRATE &&
        b->last_phase != COMPANION_PHASE_CELEBRATE) {
        memory_note(b, state, COMPANION_MEMORY_FOCUS_DONE);
        if (companion_pet_is_golden(&state->pet) && (xs32(&b->rng) % 100u) < 25u) {
            b->gift_until_ms = now_ms + 30000u;
            set_event(b, COMPANION_BEHAVIOR_EVENT_FOR_YOU, now_ms, 4000u);
        }
    }
    if (state->notice_seconds > 0 && state->notice != b->last_notice) {
        switch (state->notice) {
        case COMPANION_NOTICE_REUNION:
            memory_note(b, state, COMPANION_MEMORY_REUNION);
            break;
        case COMPANION_NOTICE_LEVEL_UP:
            memory_note(b, state, COMPANION_MEMORY_LEVEL_UP);
            break;
        case COMPANION_NOTICE_CURED:
            memory_note(b, state, COMPANION_MEMORY_CURED);
            break;
        default:
            break;
        }
    }
    if (state->weather != b->last_weather) {
        if (state->weather == COMPANION_WEATHER_RAIN)
            memory_note(b, state, COMPANION_MEMORY_RAIN);
        else if (state->weather == COMPANION_WEATHER_SNOW)
            memory_note(b, state, COMPANION_MEMORY_SNOW);
    }
    if (state->pet.sick && !b->last_sick) memory_note(b, state, COMPANION_MEMORY_SICK);
    if (!state->pet.sick && b->last_sick) memory_note(b, state, COMPANION_MEMORY_CURED);

    b->last_phase = (uint8_t)state->phase;
    b->last_weather = (uint8_t)state->weather;
    b->last_notice = state->notice_seconds > 0 ? (uint8_t)state->notice
                                               : (uint8_t)COMPANION_NOTICE_NONE;
    b->last_sick = state->pet.sick;
}

static void move_toward(uint8_t *value, int target, int step)
{
    if (!value) return;
    if (target < 0) target = 0;
    if (target > 100) target = 100;
    if (*value < target) {
        int delta = target - (int)*value;
        *value = (uint8_t)(delta <= step ? target : (int)*value + step);
    } else if (*value > target) {
        int delta = (int)*value - target;
        *value = (uint8_t)(delta <= step ? target : (int)*value - step);
    }
}

static int hour_from_state(const companion_state_t *state)
{
    if (!state || !state->time_valid || state->clock[0] < '0' || state->clock[0] > '2' ||
        state->clock[1] < '0' || state->clock[1] > '9')
        return 12;
    return (state->clock[0] - '0') * 10 + (state->clock[1] - '0');
}

static void build_context(const companion_state_t *state, behavior_context_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    if (!state) return;
    ctx->hour = hour_from_state(state);
    ctx->morning = ctx->hour >= 6 && ctx->hour <= 10;
    ctx->sunset = ctx->hour >= 17 && ctx->hour <= 19;
    ctx->evening = ctx->sunset || ctx->hour >= 20 || ctx->hour < 6;
    ctx->night = ctx->hour >= 20 || ctx->hour < 6;
    ctx->rain = state->weather == COMPANION_WEATHER_RAIN;
    ctx->snow = state->weather == COMPANION_WEATHER_SNOW;
    ctx->satiety = state->pet.satiety;
    ctx->hygiene = state->pet.hygiene;
    ctx->cozy = state->pet.daily_quirk == COMPANION_PET_QUIRK_COZY_DAY;
    ctx->playful = state->pet.daily_quirk == COMPANION_PET_QUIRK_PLAYFUL_DAY;
    ctx->study = state->pet.daily_quirk == COMPANION_PET_QUIRK_STUDY_SPARK;
    ctx->cuddly = state->pet.personality == COMPANION_PET_PERSONALITY_CUDDLY;

    switch ((companion_pet_stage_t)state->pet.stage) {
    case COMPANION_PET_STAGE_BABY:
        ctx->baby = true;
        break;
    case COMPANION_PET_STAGE_CHILD:
        ctx->child = true;
        break;
    case COMPANION_PET_STAGE_TEEN:
        ctx->teen = true;
        break;
    case COMPANION_PET_STAGE_ADULT:
        ctx->adult = true;
        break;
    default:
        ctx->baby = true;
        break;
    }
    ctx->golden = companion_pet_is_golden(&state->pet);
}

static void stage_targets(const companion_state_t *state, const behavior_context_t *ctx,
                          int *approach, int *return_home, int *autonomy)
{
    if (ctx->golden) {
        *approach = 20;
        *return_home = 50;
        *autonomy = 90;
    } else if (ctx->baby) {
        *approach = 90;
        *return_home = 90;
        *autonomy = 10;
    } else if (ctx->child) {
        *approach = 75;
        *return_home = 80;
        *autonomy = 45;
    } else if (ctx->teen) {
        /* Teen is split internally by XP, without changing stage thresholds. */
        if (state->pet.xp < 385u) {
            *approach = 35;
            *return_home = 95;
            *autonomy = 75;
        } else {
            *approach = 55;
            *return_home = 80;
            *autonomy = 70;
        }
    } else {
        *approach = 35;
        *return_home = 55;
        *autonomy = 85;
    }

    switch ((companion_pet_personality_t)state->pet.personality) {
    case COMPANION_PET_PERSONALITY_SCHOLAR:
        *approach -= 5;
        *autonomy += 10;
        break;
    case COMPANION_PET_PERSONALITY_FOODIE:
        *approach += 5;
        break;
    case COMPANION_PET_PERSONALITY_CUDDLY:
        *approach += 15;
        *return_home += 10;
        *autonomy -= 10;
        break;
    case COMPANION_PET_PERSONALITY_NIGHT_OWL:
        if (ctx->night) {
            *approach += 5;
            *autonomy += 10;
        }
        break;
    default:
        break;
    }

    if (ctx->playful) {
        *autonomy += 10;
        *approach -= 5;
    } else if (ctx->cozy) {
        *approach += 5;
        *autonomy -= 10;
    } else if (ctx->study) {
        *autonomy += 5;
        *approach -= 5;
    } else if (state->pet.daily_quirk == COMPANION_PET_QUIRK_LUCKY_SNACK) {
        *approach += 5;
    }

    if (ctx->morning) *approach += 5;
    if (ctx->sunset) *approach += 10;
    if (ctx->night) {
        *approach -= 10;
        *autonomy += 5;
    }
    if (ctx->rain || ctx->snow) *autonomy += 5;

    if (*approach < 0) *approach = 0;
    if (*approach > 100) *approach = 100;
    if (*return_home < 0) *return_home = 0;
    if (*return_home > 100) *return_home = 100;
    if (*autonomy < 0) *autonomy = 0;
    if (*autonomy > 100) *autonomy = 100;
}

static void update_needs(companion_behavior_t *b, const companion_state_t *state,
                         const behavior_context_t *ctx, uint32_t now_ms)
{
    if (b->last_need_ms == 0) {
        b->last_need_ms = now_ms;
        return;
    }
    uint32_t elapsed_ms = now_ms - b->last_need_ms;
    if (elapsed_ms < 1000u) return;
    uint32_t seconds = elapsed_ms / 1000u;
    if (seconds > 10u) seconds = 10u;
    b->last_need_ms += seconds * 1000u;

    int approach, return_home, autonomy;
    stage_targets(state, ctx, &approach, &return_home, &autonomy);

    /* Slow, smoothed mood noise. Teen gets the largest amplitude because its
     * stage is meant to feel contradictory, not random per frame. */
    if ((xs32(&b->rng) % 10u) == 0u) {
        int amplitude = ctx->teen ? (state->pet.xp < 385u ? 16 : 8)
                                 : (ctx->baby ? 3 : 6);
        b->mood_noise = (int8_t)((int)(xs32(&b->rng) % (uint32_t)(amplitude * 2 + 1)) - amplitude);
    }
    approach += b->mood_noise;
    if (ctx->teen) autonomy += b->mood_noise / 2;

    /* A director event is a one-off perturbation of the need lines, never a
     * stat penalty. It decays naturally because the targets rebuild each tick. */
    if (b->director.active_event != COMPANION_EVENT_NONE) {
        companion_director_effect_t effect =
            companion_director_effect(b->director.active_event);
        approach += effect.approach;
        return_home += effect.return_home;
        autonomy += effect.autonomy;
    }

    int step = (int)seconds;
    move_toward(&b->approach, approach, step);
    move_toward(&b->return_home, return_home, step);
    move_toward(&b->autonomy, autonomy, step);

    int comfort = ((int)state->pet.satiety + state->pet.mood + state->pet.hygiene +
                   state->pet.health) / 4;
    move_toward(&b->comfort, comfort, step);

    if (b->current == COMPANION_BEHAVIOR_SETTLE) {
        if (b->boredom < 100u) b->boredom = (uint8_t)(b->boredom + seconds);
    } else if (b->boredom > 0u) {
        uint32_t drop = seconds * 2u;
        b->boredom = drop >= b->boredom ? 0u : (uint8_t)(b->boredom - drop);
    }
}

static bool behavior_phase_ok(const companion_state_t *state)
{
    if (!state) return false;
    if (state->phase != COMPANION_PHASE_COMPANION) return false;
    if (state->pet_action_seconds > 0 || state->notice_seconds > 0) return false;
    return true;
}

static bool behavior_content_ok(const companion_state_t *state)
{
    if (!state) return false;
    if (state->vitality != COMPANION_VITALITY_FULL) return false;
    if (state->lonely || state->pet.hygiene < 20 || state->pet.mood < 45) return false;
    return true;
}

static bool behavior_gate(companion_behavior_id_t id, const behavior_context_t *ctx,
                          bool content_ok)
{
    switch (id) {
    case COMPANION_BEHAVIOR_SETTLE:
    case COMPANION_BEHAVIOR_RETURN_TO_SAFE:
        return true;
    case COMPANION_BEHAVIOR_NAP:
        return content_ok;
    case COMPANION_BEHAVIOR_POT_CURIOUS:
        return content_ok && ctx->baby;
    case COMPANION_BEHAVIOR_LOOK_AT_USER:
    case COMPANION_BEHAVIOR_WINDOW_WATCH:
    case COMPANION_BEHAVIOR_PEEK:
    case COMPANION_BEHAVIOR_WANDER:
    case COMPANION_BEHAVIOR_SELF_PLAY:
    case COMPANION_BEHAVIOR_YAWN:
        return content_ok && !ctx->baby;
    case COMPANION_BEHAVIOR_WEATHER_WATCH:
        return content_ok && !ctx->baby && (ctx->rain || ctx->snow);
    case COMPANION_BEHAVIOR_SNACK_LOOK:
        return content_ok && !ctx->baby && ctx->satiety < 45u;
    case COMPANION_BEHAVIOR_GROOM:
        return content_ok && !ctx->baby && ctx->hygiene < 60u;
    case COMPANION_BEHAVIOR_SILL_INSPECT:
        return content_ok && !ctx->baby;
    case COMPANION_BEHAVIOR_PERSONALITY_RITUAL:
        return content_ok && ctx->adult;
    case COMPANION_BEHAVIOR_REVERSE_CARE:
        return content_ok && ctx->golden;
    default:
        return false;
    }
}

static int behavior_score(companion_behavior_id_t id, const companion_behavior_t *b,
                          const companion_state_t *state, const behavior_context_t *ctx,
                          bool content_ok)
{
    int approach = b->approach;
    int autonomy = b->autonomy;
    int boredom = b->boredom;
    int mood = state->pet.mood;
    int satiety = state->pet.satiety;

    switch (id) {
    case COMPANION_BEHAVIOR_SETTLE:
        return 16 + (100 - approach) / 4 + (100 - autonomy) / 4;
    case COMPANION_BEHAVIOR_LOOK_AT_USER:
        return approach * 7 / 10 + state->pet.bond / 50 +
               (ctx->evening ? 10 : 0) + (ctx->cuddly ? 15 : 0) +
               companion_behavior_memory_weight(b, COMPANION_MEMORY_FOCUS_DONE) / 4 +
               companion_behavior_memory_weight(b, COMPANION_MEMORY_REUNION) / 4;
    case COMPANION_BEHAVIOR_WINDOW_WATCH:
        return approach * 4 / 10 + autonomy * 4 / 10 +
               ((ctx->rain || ctx->snow) ? 15 : 0) +
               ((ctx->morning || ctx->sunset) ? 10 : 0) +
               (ctx->study ? 12 : 0);
    case COMPANION_BEHAVIOR_PEEK:
        return approach * 3 / 10 + autonomy * 3 / 10 +
               (ctx->teen ? 15 : 0) + (ctx->child ? 5 : 0);
    case COMPANION_BEHAVIOR_WANDER:
        return autonomy * 7 / 10 + boredom / 3 +
               (ctx->child ? 10 : 0) + (ctx->playful ? 10 : 0) -
               (ctx->cozy ? 10 : 0);
    case COMPANION_BEHAVIOR_SELF_PLAY:
        return autonomy * 5 / 10 + mood / 4 + boredom / 4 +
               (ctx->playful ? 20 : 0) - (ctx->cozy ? 10 : 0) +
               companion_behavior_memory_weight(b, COMPANION_MEMORY_PLAY) / 5 +
               companion_behavior_memory_weight(b, COMPANION_MEMORY_LEVEL_UP) / 5;
    case COMPANION_BEHAVIOR_NAP:
        return (100 - satiety) / 2 + (ctx->cozy ? 20 : 0) +
               (ctx->night ? 20 : 0) - (ctx->playful ? 10 : 0) +
               (ctx->baby ? 10 : 0);
    case COMPANION_BEHAVIOR_YAWN:
        return (100 - satiety) / 3 + (ctx->evening ? 15 : 0);
    case COMPANION_BEHAVIOR_PERSONALITY_RITUAL:
        return 35 + autonomy / 5;
    case COMPANION_BEHAVIOR_REVERSE_CARE:
        return 20 + (ctx->night ? 30 : 0) + state->pet.bond / 50;
    case COMPANION_BEHAVIOR_POT_CURIOUS:
        return 45 + approach / 4;
    case COMPANION_BEHAVIOR_WEATHER_WATCH:
        return 28 + autonomy / 4 + (ctx->snow ? 10 : 0) +
               (ctx->rain ? 5 : 0) + (ctx->teen ? 5 : 0) +
               (ctx->rain ? companion_behavior_memory_weight(b, COMPANION_MEMORY_RAIN) / 4 : 0) +
               (ctx->snow ? companion_behavior_memory_weight(b, COMPANION_MEMORY_SNOW) / 4 : 0);
    case COMPANION_BEHAVIOR_SNACK_LOOK:
        return (45 - satiety) * 3 + approach / 4 +
               companion_behavior_memory_weight(b, COMPANION_MEMORY_FEED) / 5;
    case COMPANION_BEHAVIOR_GROOM:
        return (60 - ctx->hygiene) * 2 + autonomy / 5 -
               companion_behavior_memory_weight(b, COMPANION_MEMORY_CLEAN) / 5;
    case COMPANION_BEHAVIOR_SILL_INSPECT:
        return 8 + companion_behavior_memory_weight(b, COMPANION_MEMORY_FEED) / 2 +
               companion_behavior_memory_weight(b, COMPANION_MEMORY_PLAY) / 3 +
               autonomy / 5;
    case COMPANION_BEHAVIOR_RETURN_TO_SAFE:
        if (!content_ok) {
            return 70 + (100 - b->comfort) / 2 + b->return_home / 4 +
                   companion_behavior_memory_weight(b, COMPANION_MEMORY_SICK) / 5;
        }
        return b->return_home * 4 / 10 + (100 - autonomy) / 5 - 20;
    default:
        return -1000;
    }
}

static uint32_t behavior_duration(companion_behavior_t *b, companion_behavior_id_t id)
{
    switch (id) {
    case COMPANION_BEHAVIOR_SETTLE:       return rand_between(b, 6000, 12000);
    case COMPANION_BEHAVIOR_LOOK_AT_USER: return rand_between(b, 6000, 8000);
    case COMPANION_BEHAVIOR_WINDOW_WATCH: return rand_between(b, 8000, 16000);
    case COMPANION_BEHAVIOR_PEEK:         return rand_between(b, 4000, 6000);
    case COMPANION_BEHAVIOR_WANDER:       return rand_between(b, 8000, 14000);
    case COMPANION_BEHAVIOR_SELF_PLAY:    return rand_between(b, 6000, 10000);
    case COMPANION_BEHAVIOR_NAP:          return rand_between(b, 10000, 20000);
    case COMPANION_BEHAVIOR_YAWN:         return 4800;
    case COMPANION_BEHAVIOR_PERSONALITY_RITUAL: return rand_between(b, 8000, 12000);
    case COMPANION_BEHAVIOR_POT_CURIOUS:  return rand_between(b, 4000, 6000);
    case COMPANION_BEHAVIOR_WEATHER_WATCH: return rand_between(b, 8000, 12000);
    case COMPANION_BEHAVIOR_SNACK_LOOK:   return rand_between(b, 4000, 6000);
    case COMPANION_BEHAVIOR_GROOM:        return rand_between(b, 5000, 8000);
    case COMPANION_BEHAVIOR_SILL_INSPECT: return rand_between(b, 5000, 8000);
    case COMPANION_BEHAVIOR_RETURN_TO_SAFE: return rand_between(b, 6000, 10000);
    case COMPANION_BEHAVIOR_REVERSE_CARE: return rand_between(b, 8000, 12000);
    case COMPANION_BEHAVIOR_REACT_TO_CARE: return 3000;
    default:                              return 6000;
    }
}

static int8_t behavior_direction(companion_behavior_t *b, companion_behavior_id_t id)
{
    if (id == COMPANION_BEHAVIOR_WANDER) {
        return (xs32(&b->rng) & 1u) ? -1 : 1;
    }
    if (id == COMPANION_BEHAVIOR_PEEK) return 1;
    if (id == COMPANION_BEHAVIOR_SNACK_LOOK) return 1;
    if (id == COMPANION_BEHAVIOR_SILL_INSPECT) return 1;
    return 0;
}

static void start_behavior(companion_behavior_t *b, companion_behavior_id_t id,
                           uint32_t now_ms)
{
    if (id != COMPANION_BEHAVIOR_SETTLE && b->current != (uint8_t)id) {
        b->boredom = b->boredom > 20u ? (uint8_t)(b->boredom - 20u) : 0u;
    }
    b->current = (uint8_t)id;
    b->started_ms = now_ms;
    b->duration_ms = behavior_duration(b, id);
    b->direction = behavior_direction(b, id);
    b->next_eval_ms = now_ms + b->duration_ms;
}

static uint32_t behavior_cooldown_ms(companion_behavior_id_t id)
{
    switch (id) {
    case COMPANION_BEHAVIOR_LOOK_AT_USER:      return 20000;
    case COMPANION_BEHAVIOR_WINDOW_WATCH:      return 25000;
    case COMPANION_BEHAVIOR_PEEK:              return 20000;
    case COMPANION_BEHAVIOR_WANDER:            return 15000;
    case COMPANION_BEHAVIOR_SELF_PLAY:         return 30000;
    case COMPANION_BEHAVIOR_NAP:               return 60000;
    case COMPANION_BEHAVIOR_YAWN:              return 45000;
    case COMPANION_BEHAVIOR_PERSONALITY_RITUAL:return 60000;
    case COMPANION_BEHAVIOR_POT_CURIOUS:       return 20000;
    case COMPANION_BEHAVIOR_WEATHER_WATCH:     return 30000;
    case COMPANION_BEHAVIOR_SNACK_LOOK:        return 40000;
    case COMPANION_BEHAVIOR_GROOM:             return 60000;
    case COMPANION_BEHAVIOR_SILL_INSPECT:      return 25000;
    case COMPANION_BEHAVIOR_RETURN_TO_SAFE:    return 30000;
    case COMPANION_BEHAVIOR_REVERSE_CARE:     return 120000;
    default:                                   return 0;
    }
}

static void select_behavior(companion_behavior_t *b, const companion_state_t *state,
                            const behavior_context_t *ctx, uint32_t now_ms,
                            bool content_ok)
{
    int best_score = -1000;
    companion_behavior_id_t best = COMPANION_BEHAVIOR_SETTLE;

    /* Put the behavior that just finished on cooldown, so it cannot be
     * selected again immediately and the pet does not get stuck in a loop. */
    if (b->current != COMPANION_BEHAVIOR_SETTLE && b->duration_ms > 0u &&
        (int32_t)(now_ms - (b->started_ms + b->duration_ms)) >= 0) {
        b->cooldown_until[b->current] = now_ms +
            behavior_cooldown_ms((companion_behavior_id_t)b->current);
    }

    for (int id = 0; id < COMPANION_BEHAVIOR_COUNT; id++) {
        companion_behavior_id_t candidate = (companion_behavior_id_t)id;
        if (!behavior_gate(candidate, ctx, content_ok)) continue;
        if (candidate != COMPANION_BEHAVIOR_SETTLE &&
            (int32_t)(b->cooldown_until[id] - now_ms) > 0) continue;
        int score = behavior_score(candidate, b, state, ctx, content_ok);
        score += (int)(xs32(&b->rng) % 11u) - 5;
        if (candidate == (companion_behavior_id_t)b->current &&
            b->current != COMPANION_BEHAVIOR_SETTLE) {
            score += 12; /* hysteresis: keep the current behavior */
        }
        if (score > best_score) {
            best_score = score;
            best = candidate;
        }
    }

    if (best_score < BEHAVIOR_MIN_SCORE) best = COMPANION_BEHAVIOR_SETTLE;
    start_behavior(b, best, now_ms);
}

void companion_behavior_init(companion_behavior_t *b, uint32_t seed)
{
    if (!b) return;
    memset(b, 0, sizeof(*b));
    b->rng = seed ? seed : 0x9e3779b9u;
    b->approach = 60;
    b->return_home = 60;
    b->autonomy = 40;
    b->comfort = 80;
    b->current = COMPANION_BEHAVIOR_SETTLE;
    b->last_phase = 0xffu;
    b->last_weather = 0xffu;
    b->last_notice = 0xffu;
    b->memory_day = 0;
    /* Director starts enabled; the seed is derived from the behavior RNG so a
     * fixed seed reproduces the whole schedule for host tests. */
    companion_director_init(&b->director, seed ^ 0x85ebca6bu);
    b->director.enabled = true;
    b->initialized = true;
}

void companion_behavior_tick(companion_behavior_t *b, const companion_state_t *state,
                             uint32_t now_ms)
{
    if (!b || !state) return;
    if (!b->initialized) companion_behavior_init(b, 0x9e3779b9u);

    behavior_context_t ctx;
    build_context(state, &ctx);
    update_needs(b, state, &ctx, now_ms);
    if (state->phase == COMPANION_PHASE_COMPANION &&
        b->last_phase == COMPANION_PHASE_FOCUS) {
        b->focus_end_ms = now_ms;
    }
    note_state_events(b, state, now_ms);

    if (companion_pet_is_golden(&state->pet) && state->day_key > 0 &&
        (ctx.hour >= 23 || ctx.hour < 6) &&
        (state->phase == COMPANION_PHASE_FOCUS ||
         (b->focus_end_ms != 0u &&
          (uint32_t)(now_ms - b->focus_end_ms) < 10u * 60u * 1000u)) &&
        b->rest_soon_day != state->day_key) {
        b->rest_soon_day = state->day_key;
        set_event(b, COMPANION_BEHAVIOR_EVENT_REST_SOON, now_ms, 6000u);
    }

    /* Window-world director: at most one scheduled event per day. */
    {
        companion_director_event_t fired =
            companion_director_tick(&b->director, state, now_ms);
        if (fired != COMPANION_EVENT_NONE) b->event_id = (uint8_t)fired;
    }

    /* Care action in progress: suspend autonomy and remember to react after it. */
    if (state->pet_action_seconds > 0) {
        if (state->pet_action_seconds > b->last_action_sec &&
            state->pet_action_result == COMPANION_PET_ACTION_OK) {
            switch (state->pet_action) {
            case COMPANION_PET_ACTION_FEED:
                memory_note(b, state, COMPANION_MEMORY_FEED);
                break;
            case COMPANION_PET_ACTION_PLAY:
                memory_note(b, state, COMPANION_MEMORY_PLAY);
                break;
            case COMPANION_PET_ACTION_CLEAN:
                memory_note(b, state, COMPANION_MEMORY_CLEAN);
                break;
            case COMPANION_PET_ACTION_MEDICINE:
                memory_note(b, state, COMPANION_MEMORY_MEDICINE);
                break;
            default:
                break;
            }
        }
        if (state->pet_action_result == COMPANION_PET_ACTION_OK)
            b->react_pending = true;
        b->last_action_sec = state->pet_action_seconds;
        b->current = COMPANION_BEHAVIOR_SETTLE;
        b->started_ms = now_ms;
        b->duration_ms = 0;
        b->direction = 0;
        return;
    }
    b->last_action_sec = 0;

    if (!behavior_phase_ok(state)) {
        b->react_pending = false;
        b->current = COMPANION_BEHAVIOR_SETTLE;
        b->started_ms = now_ms;
        b->duration_ms = 0;
        b->direction = 0;
        return;
    }

    bool content_ok = behavior_content_ok(state);
    if (!content_ok) {
        b->react_pending = false;
        if (b->current != COMPANION_BEHAVIOR_SETTLE &&
            b->current != COMPANION_BEHAVIOR_RETURN_TO_SAFE) {
            start_behavior(b, COMPANION_BEHAVIOR_RETURN_TO_SAFE, now_ms);
            return;
        }
    }

    if (b->react_pending) {
        b->react_pending = false;
        if (content_ok) {
            start_behavior(b, COMPANION_BEHAVIOR_REACT_TO_CARE, now_ms);
            return;
        }
    }

    if (b->duration_ms == 0 ||
        (int32_t)(now_ms - (b->started_ms + b->duration_ms)) >= 0) {
        select_behavior(b, state, &ctx, now_ms, content_ok);
    }
}

companion_behavior_view_t companion_behavior_view(const companion_behavior_t *b,
                                                   uint32_t now_ms)
{
    companion_behavior_view_t view = {0};
    if (!b || !b->initialized) {
        view.id = COMPANION_BEHAVIOR_SETTLE;
        return view;
    }
    view.id = b->current < COMPANION_BEHAVIOR_COUNT ? b->current : COMPANION_BEHAVIOR_SETTLE;
    if (b->event != COMPANION_BEHAVIOR_EVENT_NONE &&
        (int32_t)(b->event_until_ms - now_ms) > 0) {
        view.event = b->event;
    }
    view.gift = (int32_t)(b->gift_until_ms - now_ms) > 0;
    view.duration_ms = b->duration_ms;
    view.direction = b->direction;
    if (b->duration_ms > 0u && (int32_t)(now_ms - b->started_ms) > 0) {
        view.elapsed_ms = now_ms - b->started_ms;
        if (view.elapsed_ms > b->duration_ms) view.elapsed_ms = b->duration_ms;
        view.progress_pct = (uint8_t)((view.elapsed_ms * 100u) / b->duration_ms);
    }
    return view;
}

const char *companion_behavior_event_name(uint8_t event)
{
    switch ((companion_behavior_event_t)event) {
    case COMPANION_BEHAVIOR_EVENT_REST_SOON:    return "rest_soon";
    case COMPANION_BEHAVIOR_EVENT_FOR_YOU:      return "for_you";
    case COMPANION_BEHAVIOR_EVENT_WELCOME_HOME: return "welcome_home";
    default:                                    return "none";
    }
}

const char *companion_behavior_memory_name(companion_behavior_memory_kind_t kind)
{
    switch (kind) {
    case COMPANION_MEMORY_FEED:      return "feed";
    case COMPANION_MEMORY_PLAY:      return "play";
    case COMPANION_MEMORY_CLEAN:     return "clean";
    case COMPANION_MEMORY_MEDICINE:  return "medicine";
    case COMPANION_MEMORY_FOCUS_DONE:return "focus_done";
    case COMPANION_MEMORY_REUNION:   return "reunion";
    case COMPANION_MEMORY_LEVEL_UP:  return "level_up";
    case COMPANION_MEMORY_SICK:      return "sick";
    case COMPANION_MEMORY_CURED:     return "cured";
    case COMPANION_MEMORY_RAIN:      return "rain";
    case COMPANION_MEMORY_SNOW:      return "snow";
    default:                         return "none";
    }
}

const char *companion_behavior_name(companion_behavior_id_t id)
{
    switch (id) {
    case COMPANION_BEHAVIOR_SETTLE:            return "settle";
    case COMPANION_BEHAVIOR_LOOK_AT_USER:      return "look_at_user";
    case COMPANION_BEHAVIOR_WINDOW_WATCH:      return "window_watch";
    case COMPANION_BEHAVIOR_PEEK:              return "peek";
    case COMPANION_BEHAVIOR_WANDER:            return "wander";
    case COMPANION_BEHAVIOR_SELF_PLAY:         return "self_play";
    case COMPANION_BEHAVIOR_NAP:               return "nap";
    case COMPANION_BEHAVIOR_YAWN:              return "yawn";
    case COMPANION_BEHAVIOR_GROOM:             return "groom";
    case COMPANION_BEHAVIOR_SILL_INSPECT:      return "sill_inspect";
    case COMPANION_BEHAVIOR_SNACK_LOOK:        return "snack_look";
    case COMPANION_BEHAVIOR_WEATHER_WATCH:     return "weather_watch";
    case COMPANION_BEHAVIOR_PERSONALITY_RITUAL:return "personality_ritual";
    case COMPANION_BEHAVIOR_RETURN_TO_SAFE:    return "return_to_safe";
    case COMPANION_BEHAVIOR_REACT_TO_CARE:     return "react_to_care";
    case COMPANION_BEHAVIOR_REVERSE_CARE:      return "reverse_care";
    case COMPANION_BEHAVIOR_POT_CURIOUS:       return "pot_curious";
    default:                                   return "unknown";
    }
}
