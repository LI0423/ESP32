#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "companion_director.h"
#include "companion_model.h"
#include "companion_pet.h"

static companion_state_t make_state(void)
{
    companion_state_t state;
    memset(&state, 0, sizeof(state));
    state.phase = COMPANION_PHASE_COMPANION;
    state.time_valid = true;
    state.pet.stage = COMPANION_PET_STAGE_CHILD;
    state.pet.xp = 100;
    state.pet.bond = 200;
    state.pet.satiety = 80;
    state.pet.health = 100;
    state.pet.mood = 80;
    state.pet.hygiene = 100;
    state.pet.food = 5;
    state.weather = COMPANION_WEATHER_CLEAR;
    state.day_key = 20261201;
    strcpy(state.clock, "15:30");
    return state;
}

/* Budget table matches BALANCE_SHEET.md 10.3. */
static void test_budget_table(void)
{
    assert(companion_director_budget_for_stage(COMPANION_PET_STAGE_BABY) == 0);
    assert(companion_director_budget_for_stage(COMPANION_PET_STAGE_CHILD) == 30);
    assert(companion_director_budget_for_stage(COMPANION_PET_STAGE_TEEN) == 60);
    assert(companion_director_budget_for_stage(COMPANION_PET_STAGE_ADULT) == 50);
}

/* Labels must fit the 5x7 ASCII slot: <= 14 characters, never NUL for 1..8. */
static void test_labels(void)
{
    for (uint8_t e = COMPANION_EVENT_BUTTERFLY; e < COMPANION_EVENT_COUNT; e++) {
        const char *label = companion_director_event_label(e);
        assert(label != NULL);
        assert(strlen(label) <= 14);
        assert(strcmp(label, "DREAMT OF U") != 0 || strlen(label) == 11);
    }
    assert(companion_director_event_label(COMPANION_EVENT_NONE) == NULL);
    assert(strcmp(companion_director_event_name(COMPANION_EVENT_TIDYING), "tidying") == 0);
}

/* BABY has no budget, so the director can never fire for it. */
static void test_baby_never_fires(void)
{
    companion_director_t d;
    companion_director_init(&d, 1234u);
    d.enabled = true;
    companion_state_t state = make_state();
    state.pet.stage = COMPANION_PET_STAGE_BABY;

    for (uint32_t t = 0; t < 40u * 3600u * 1000u; t += 60u * 1000u) {
        companion_director_event_t e = companion_director_tick(&d, &state, t);
        assert(e == COMPANION_EVENT_NONE);
    }
}

/* A single day yields at most one event, and only after the scheduled hour. */
static void test_one_event_per_day(void)
{
    companion_director_t d;
    companion_director_init(&d, 777u);
    d.enabled = true;
    companion_state_t state = make_state();
    state.pet.age_days = 10; /* past newbie protection */

    /* Before the scheduled hour (drawn from 11..20) nothing may fire. */
    int fired = 0;
    state.clock[0] = '0'; state.clock[1] = '6';
    for (uint32_t t = 0; t < 30u * 1000u; t += 1000u) {
        if (companion_director_tick(&d, &state, t) != COMPANION_EVENT_NONE) fired++;
    }
    assert(fired == 0);

    /* Inside the 11:00-21:00 window the day's single event is released once.
     * 20:00 is the only hour guaranteed to be past *any* target drawn from
     * 11..20 while still inside the window. */
    state.clock[0] = '2'; state.clock[1] = '0';
    for (uint32_t t = 100000u; t < 200000u; t += 1000u) {
        if (companion_director_tick(&d, &state, t) != COMPANION_EVENT_NONE) fired++;
    }
    assert(fired == 1);

    /* Rest of the same day: nothing more. */
    for (uint32_t t = 300000u; t < 400000u; t += 1000u) {
        assert(companion_director_tick(&d, &state, t) == COMPANION_EVENT_NONE);
    }
}

/* The phase cycle is S, A, C, C ... so at most every fourth day stirs. */
static void test_phase_cycle(void)
{
    companion_director_t d;
    companion_director_init(&d, 2024u);
    d.enabled = true;
    companion_state_t state = make_state();
    state.pet.age_days = 10;
    state.pet.stage = COMPANION_PET_STAGE_ADULT;
    state.clock[0] = '2'; state.clock[1] = '0';

    assert(d.phase == (uint8_t)COMPANION_DIRECTOR_PHASE_STIRRING);
    int firing_days = 0;
    for (int day = 0; day < 8; day++) {
        state.day_key = 20261201 + day;
        if (companion_director_tick(&d, &state, (uint32_t)(day * 100000 + 1000)) !=
            COMPANION_EVENT_NONE)
            firing_days++;
    }
    /* One event in the first stirring day, then one more on day 5. */
    assert(firing_days == 2);
}

/* Regression: an event scheduled for 11:00 must NOT fire when the board only
 * becomes aware of the time at 22:00+ (late boot), nor fire at night at all. */
static void test_no_event_outside_day_window(void)
{
    companion_director_t d;
    companion_director_init(&d, 555u);
    d.enabled = true;
    companion_state_t state = make_state();
    state.pet.age_days = 10;
    state.pet.stage = COMPANION_PET_STAGE_ADULT;
    d.target_hour = 11; /* earliest slot, the worst case for a stale fire */

    const char *late[] = {"21:00", "22:30", "23:59", "00:10", "05:00"};
    for (size_t i = 0; i < sizeof(late) / sizeof(late[0]); i++) {
        strcpy(state.clock, late[i]);
        for (uint32_t t = 0; t < 20u * 1000u; t += 1000u) {
            assert(companion_director_tick(&d, &state, t) == COMPANION_EVENT_NONE);
        }
    }

    /* Inside the window and past any drawn target hour it does fire.
     * NOTE: roll_day() re-draws target_hour from 11..20, so a target set by the
     * test is overwritten - 20:30 is the only safe "past target" time. */
    strcpy(state.clock, "20:30");
    companion_director_event_t fired = COMPANION_EVENT_NONE;
    for (uint32_t t = 0; t < 20u * 1000u; t += 1000u) {
        companion_director_event_t e = companion_director_tick(&d, &state, t);
        if (e != COMPANION_EVENT_NONE) { fired = e; break; }
    }
    assert(fired != COMPANION_EVENT_NONE);
}

/* An unusable clock (invalid time or the "--:--" placeholder) never fires. */
static void test_invalid_clock_never_fires(void)
{
    companion_director_t d;
    companion_director_init(&d, 606u);
    d.enabled = true;
    companion_state_t state = make_state();
    state.pet.age_days = 10;
    state.pet.stage = COMPANION_PET_STAGE_ADULT;

    strcpy(state.clock, "--:--");
    state.time_valid = true; /* worst case: bogus clock but claimed valid */
    for (uint32_t t = 0; t < 20u * 1000u; t += 1000u) {
        assert(companion_director_tick(&d, &state, t) == COMPANION_EVENT_NONE);
    }

    strcpy(state.clock, "15:00");
    state.time_valid = false;
    for (uint32_t t = 21u * 1000u; t < 40u * 1000u; t += 1000u) {
        assert(companion_director_tick(&d, &state, t) == COMPANION_EVENT_NONE);
    }
}

/* Focus mode and sleep must never be disturbed by an event. */
static void test_no_event_during_focus(void)
{
    companion_director_t d;
    companion_director_init(&d, 999u);
    d.enabled = true;
    companion_state_t state = make_state();
    state.clock[0] = '2'; state.clock[1] = '0'; /* inside window, past target */
    state.phase = COMPANION_PHASE_FOCUS;

    for (uint32_t t = 0; t < 20u * 1000u; t += 1000u) {
        assert(companion_director_tick(&d, &state, t) == COMPANION_EVENT_NONE);
    }
}

/* Kill switch: disabling the director restores the previous behaviour exactly. */
static void test_kill_switch(void)
{
    companion_director_t d;
    companion_director_init(&d, 424242u);
    d.enabled = false;
    companion_state_t state = make_state();
    state.clock[0] = '2'; state.clock[1] = '0'; /* inside window, past target */

    for (uint32_t t = 0; t < 40u * 1000u; t += 1000u) {
        assert(companion_director_tick(&d, &state, t) == COMPANION_EVENT_NONE);
    }
}

/* An event expires after its visible window. */
static void test_event_expiry_and_force(void)
{
    companion_director_t d;
    companion_director_init(&d, 1u);
    companion_director_force(&d, COMPANION_EVENT_THUNDER, 5000u);
    assert(companion_director_active(&d, 5000u) == COMPANION_EVENT_THUNDER);
    assert(companion_director_active(&d, 5000u + 11u * 1000u) == COMPANION_EVENT_THUNDER);
    assert(companion_director_active(&d, 5000u + 13u * 1000u) == COMPANION_EVENT_NONE);

    /* Out-of-range force values are ignored. */
    companion_director_force(&d, 0, 200000u);
    companion_director_force(&d, COMPANION_EVENT_COUNT, 200000u);
    assert(companion_director_active(&d, 200000u) == COMPANION_EVENT_NONE);
}

/* Weather biases the sample: rain must favour thunder over many days. */
static void test_weather_weighting(void)
{
    int thunder_clear = 0;
    int thunder_rain = 0;

    for (int day = 0; day < 8; day++) {
        companion_director_t d;
        companion_director_init(&d, (uint32_t)(9000 + day));
        d.enabled = true;
        companion_state_t state = make_state();
        state.pet.stage = COMPANION_PET_STAGE_TEEN; /* budget 60 */
        state.day_key = 20261201 + day;
        state.clock[0] = '2'; state.clock[1] = '0';

        state.weather = COMPANION_WEATHER_CLEAR;
        if (companion_director_tick(&d, &state, 1000u) == COMPANION_EVENT_THUNDER)
            thunder_clear++;

        companion_director_t r;
        companion_director_init(&r, (uint32_t)(9000 + day));
        r.enabled = true;
        state.weather = COMPANION_WEATHER_RAIN;
        if (companion_director_tick(&r, &state, 1000u) == COMPANION_EVENT_THUNDER)
            thunder_rain++;
    }
    /* Rain multiplies thunder/spill by 3, so it must not lose to clear. */
    assert(thunder_rain >= thunder_clear);
}

/* Newbie protection: early events are only the gentle ones. */
static void test_newbie_protection(void)
{
    for (uint32_t seed = 1; seed < 60u; seed++) {
        companion_director_t d;
        companion_director_init(&d, seed);
        d.enabled = true;
        companion_state_t state = make_state();
        state.pet.stage = COMPANION_PET_STAGE_CHILD;
        state.clock[0] = '2'; state.clock[1] = '0';

        companion_director_event_t e = companion_director_tick(&d, &state, 1000u);
        if (e == COMPANION_EVENT_NONE) continue;
        assert(e == COMPANION_EVENT_BUTTERFLY || e == COMPANION_EVENT_LEAF_GIFT ||
               e == COMPANION_EVENT_PLAY_TIME || e == COMPANION_EVENT_DREAMT ||
               e == COMPANION_EVENT_TIDYING);
    }
}

/* Cadence: the S(1) A(1) C(2) cycle means one event per four days, so a long
 * run must land near 25% regardless of seed. This catches a phase machine that
 * stalls, double-fires, or drifts when C is lengthened. */
static void test_event_cadence(void)
{
    for (uint32_t seed = 1; seed <= 5; seed++) {
        companion_director_t d;
        companion_director_init(&d, seed);
        d.enabled = true;

        int fired = 0;
        for (int day = 0; day < 40; day++) {
            companion_state_t state = make_state();
            state.pet.age_days = 30;
            state.pet.stage = COMPANION_PET_STAGE_ADULT;
            state.day_key = 20261201 + day;
            state.weather = (companion_weather_t)(day % 4);
            for (int hour = 0; hour < 24; hour++) {
                snprintf(state.clock, sizeof(state.clock), "%02d:30", hour);
                uint32_t now = (uint32_t)day * 86400000u + (uint32_t)hour * 3600000u;
                if (companion_director_tick(&d, &state, now) != COMPANION_EVENT_NONE)
                    fired++;
            }
        }
        /* 40 days at one-per-four = 10. Require the exact cycle, not a range:
         * the machine is deterministic given a seed. */
        if (fired != 10) {
            fprintf(stderr, "seed %u fired %d events in 40 days, expected 10\n",
                    seed, fired);
            assert(fired == 10);
        }
    }
}

/* Same seed reproduces the same schedule. */
static void test_deterministic(void)
{
    companion_director_t a, b;
    companion_director_init(&a, 31337u);
    companion_director_init(&b, 31337u);
    a.enabled = b.enabled = true;
    companion_state_t state = make_state();
    state.clock[0] = '2'; state.clock[1] = '0';

    for (uint32_t t = 0; t < 40000u; t += 500u) {
        companion_director_event_t ea = companion_director_tick(&a, &state, t);
        companion_director_event_t eb = companion_director_tick(&b, &state, t);
        assert(ea == eb);
    }
}

/* Effects never touch a stat: only the three need lines move. */
static void test_effects_are_bounded(void)
{
    for (uint8_t e = COMPANION_EVENT_BUTTERFLY; e < COMPANION_EVENT_COUNT; e++) {
        companion_director_effect_t eff = companion_director_effect(e);
        assert(eff.approach >= -30 && eff.approach <= 30);
        assert(eff.return_home >= -30 && eff.return_home <= 30);
        assert(eff.autonomy >= -30 && eff.autonomy <= 30);
    }
}

int main(void)
{
    test_budget_table();
    test_labels();
    test_baby_never_fires();
    test_one_event_per_day();
    test_phase_cycle();
    test_no_event_outside_day_window();
    test_invalid_clock_never_fires();
    test_no_event_during_focus();
    test_kill_switch();
    test_event_expiry_and_force();
    test_weather_weighting();
    test_newbie_protection();
    test_event_cadence();
    test_deterministic();
    test_effects_are_bounded();
    puts("companion director tests passed");
    return 0;
}
