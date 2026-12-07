#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "companion_behavior.h"
#include "companion_model.h"
#include "companion_pet.h"

static companion_state_t make_state(companion_pet_stage_t stage)
{
    companion_state_t state;
    memset(&state, 0, sizeof(state));
    state.phase = COMPANION_PHASE_COMPANION;
    state.remaining_seconds = 0;
    state.total_seconds = 0;
    state.daily_goal = 4;
    state.vitality = COMPANION_VITALITY_FULL;
    state.pet.stage = stage;
    state.pet.age_days = 3;
    state.pet.xp = 100;
    state.pet.bond = 200;
    state.pet.satiety = 80;
    state.pet.health = 100;
    state.pet.mood = 80;
    state.pet.hygiene = 80;
    state.pet.personality = COMPANION_PET_PERSONALITY_NONE;
    state.pet.daily_quirk = COMPANION_PET_QUIRK_NONE;
    state.accessory = 1;
    state.weather = COMPANION_WEATHER_CLEAR;
    strcpy(state.clock, "12:00");
    return state;
}

static void test_phase_gate(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 1234);

    companion_behavior_tick(&behavior, &state, 0);
    companion_behavior_view_t view = companion_behavior_view(&behavior, 0);
    assert(view.id < COMPANION_BEHAVIOR_COUNT);

    state.phase = COMPANION_PHASE_FOCUS;
    companion_behavior_tick(&behavior, &state, 2000);
    view = companion_behavior_view(&behavior, 2000);
    assert(view.id == COMPANION_BEHAVIOR_SETTLE);
    assert(view.duration_ms == 0);

    state.phase = COMPANION_PHASE_STANDBY;
    companion_behavior_tick(&behavior, &state, 4000);
    view = companion_behavior_view(&behavior, 4000);
    assert(view.id == COMPANION_BEHAVIOR_SETTLE);
}

static void test_baby_stays_in_pot(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_BABY);
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 99);

    for (uint32_t t = 0; t <= 120000; t += 2000) {
        companion_behavior_tick(&behavior, &state, t);
        companion_behavior_view_t view = companion_behavior_view(&behavior, t);
        assert(view.id == COMPANION_BEHAVIOR_SETTLE ||
               view.id == COMPANION_BEHAVIOR_NAP ||
               view.id == COMPANION_BEHAVIOR_POT_CURIOUS);
    }
}

static void test_child_gets_autonomous_behaviors(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 7);

    bool saw_autonomy = false;
    for (uint32_t t = 0; t <= 120000; t += 2000) {
        companion_behavior_tick(&behavior, &state, t);
        companion_behavior_view_t view = companion_behavior_view(&behavior, t);
        assert(view.id < COMPANION_BEHAVIOR_COUNT);
        if (view.id != COMPANION_BEHAVIOR_SETTLE) saw_autonomy = true;
    }
    assert(saw_autonomy);
}

static void test_react_to_care(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 42);

    state.pet_action_seconds = 3;
    state.pet_action_result = COMPANION_PET_ACTION_OK;
    companion_behavior_tick(&behavior, &state, 1000);
    assert(companion_behavior_view(&behavior, 1000).id == COMPANION_BEHAVIOR_SETTLE);

    state.pet_action_seconds = 0;
    companion_behavior_tick(&behavior, &state, 2000);
    companion_behavior_view_t view = companion_behavior_view(&behavior, 2000);
    assert(view.id == COMPANION_BEHAVIOR_REACT_TO_CARE);
    assert(view.duration_ms == 3000);
}

static void test_deterministic_seed(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_TEEN);
    state.pet.xp = 250;
    companion_behavior_t a;
    companion_behavior_t b;
    companion_behavior_init(&a, 0x12345678u);
    companion_behavior_init(&b, 0x12345678u);

    for (uint32_t t = 0; t <= 60000; t += 2000) {
        companion_behavior_tick(&a, &state, t);
        companion_behavior_tick(&b, &state, t);
        companion_behavior_view_t va = companion_behavior_view(&a, t);
        companion_behavior_view_t vb = companion_behavior_view(&b, t);
        assert(va.id == vb.id);
        assert(va.duration_ms == vb.duration_ms);
        assert(va.direction == vb.direction);
    }
}

static void test_behavior_has_variety(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 2026);

    int changes = 0;
    int last = -1;
    for (uint32_t t = 0; t <= 180000; t += 100) {
        companion_behavior_tick(&behavior, &state, t);
        companion_behavior_view_t view = companion_behavior_view(&behavior, t);
        if ((int)view.id != last) {
            if (last >= 0) changes++;
            last = (int)view.id;
        }
    }
    assert(changes >= 5);
}

static void test_weather_watch(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    state.weather = COMPANION_WEATHER_RAIN;
    state.pet.bond = 0;
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 17);

    bool saw_weather = false;
    for (uint32_t t = 0; t <= 180000; t += 100) {
        companion_behavior_tick(&behavior, &state, t);
        companion_behavior_view_t view = companion_behavior_view(&behavior, t);
        if (view.id == COMPANION_BEHAVIOR_WEATHER_WATCH) saw_weather = true;
    }
    assert(saw_weather);
}

static void test_return_to_safe_when_unwell(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    state.vitality = COMPANION_VITALITY_SICK;
    state.pet.sick = true;
    state.pet.sick_reason = COMPANION_PET_SICK_DIRT;
    state.pet.hygiene = 10;
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 23);

    companion_behavior_tick(&behavior, &state, 0);
    companion_behavior_view_t view = companion_behavior_view(&behavior, 0);
    assert(view.id == COMPANION_BEHAVIOR_RETURN_TO_SAFE);
}

static void test_snack_look_when_hungry(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    state.pet.satiety = 35;
    state.pet.bond = 0;
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 31);

    bool saw_snack = false;
    for (uint32_t t = 0; t <= 180000; t += 100) {
        companion_behavior_tick(&behavior, &state, t);
        companion_behavior_view_t view = companion_behavior_view(&behavior, t);
        if (view.id == COMPANION_BEHAVIOR_SNACK_LOOK) saw_snack = true;
    }
    assert(saw_snack);
}

static void test_sill_inspect_after_care(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 51);

    state.pet_action = COMPANION_PET_ACTION_FEED;
    state.pet_action_seconds = 3;
    state.pet_action_result = COMPANION_PET_ACTION_OK;
    companion_behavior_tick(&behavior, &state, 1000);
    assert(companion_behavior_memory_weight(&behavior, COMPANION_MEMORY_FEED) > 0);
    assert(behavior.memory_revision > 0);

    state.pet_action_seconds = 0;
    bool saw_sill = false;
    for (uint32_t t = 2000; t <= 180000; t += 100) {
        companion_behavior_tick(&behavior, &state, t);
        companion_behavior_view_t view = companion_behavior_view(&behavior, t);
        if (view.id == COMPANION_BEHAVIOR_SILL_INSPECT) saw_sill = true;
    }
    assert(saw_sill);
}

static void test_groom_when_dirty(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_CHILD);
    state.pet.hygiene = 30;
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 61);

    bool saw_groom = false;
    for (uint32_t t = 0; t <= 180000; t += 100) {
        companion_behavior_tick(&behavior, &state, t);
        companion_behavior_view_t view = companion_behavior_view(&behavior, t);
        if (view.id == COMPANION_BEHAVIOR_GROOM) saw_groom = true;
    }
    assert(saw_groom);
}

static void test_golden_reverse_care(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_ADULT);
    state.pet.xp = 1500;
    state.pet.bond = 1000;
    state.time_valid = true;
    state.day_key = 20261207;
    strcpy(state.clock, "23:30");
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 71);

    bool saw_reverse = false;
    for (uint32_t t = 0; t <= 180000; t += 100) {
        companion_behavior_tick(&behavior, &state, t);
        companion_behavior_view_t view = companion_behavior_view(&behavior, t);
        if (view.id == COMPANION_BEHAVIOR_REVERSE_CARE) saw_reverse = true;
    }
    assert(saw_reverse);
}

static void test_golden_rest_soon_event(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_ADULT);
    state.pet.xp = 1500;
    state.pet.bond = 1000;
    state.time_valid = true;
    state.day_key = 20261207;
    state.phase = COMPANION_PHASE_FOCUS;
    strcpy(state.clock, "23:30");
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 73);

    companion_behavior_tick(&behavior, &state, 1000);
    companion_behavior_view_t view = companion_behavior_view(&behavior, 1000);
    assert(view.event == COMPANION_BEHAVIOR_EVENT_REST_SOON);
}

static void test_golden_gift_after_focus(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_ADULT);
    state.pet.xp = 1500;
    state.pet.bond = 1000;
    state.time_valid = true;
    state.day_key = 20261207;
    state.phase = COMPANION_PHASE_CELEBRATE;

    bool saw_gift = false;
    for (uint32_t seed = 1; seed <= 200 && !saw_gift; seed++) {
        companion_behavior_t behavior;
        companion_behavior_init(&behavior, seed);
        companion_behavior_tick(&behavior, &state, 1000);
        companion_behavior_view_t view = companion_behavior_view(&behavior, 1000);
        if (view.gift && view.event == COMPANION_BEHAVIOR_EVENT_FOR_YOU)
            saw_gift = true;
    }
    assert(saw_gift);
}

static void test_needs_stay_bounded(void)
{
    companion_state_t state = make_state(COMPANION_PET_STAGE_TEEN);
    state.pet.xp = 500;
    companion_behavior_t behavior;
    companion_behavior_init(&behavior, 5);

    for (uint32_t t = 0; t <= 600000; t += 1000) {
        companion_behavior_tick(&behavior, &state, t);
        assert(behavior.approach <= 100);
        assert(behavior.return_home <= 100);
        assert(behavior.autonomy <= 100);
        assert(behavior.comfort <= 100);
        assert(behavior.boredom <= 100);
    }
}

int main(void)
{
    test_phase_gate();
    test_baby_stays_in_pot();
    test_child_gets_autonomous_behaviors();
    test_react_to_care();
    test_deterministic_seed();
    test_behavior_has_variety();
    test_weather_watch();
    test_return_to_safe_when_unwell();
    test_snack_look_when_hungry();
    test_sill_inspect_after_care();
    test_groom_when_dirty();
    test_golden_reverse_care();
    test_golden_rest_soon_event();
    test_golden_gift_after_focus();
    test_needs_stay_bounded();
    puts("companion behavior tests passed");
    return 0;
}
