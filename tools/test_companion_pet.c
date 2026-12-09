#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "companion_pet.h"

static struct tm make_local(int year, int month, int day, int hour, int minute)
{
    struct tm local = {0};
    local.tm_year = year - 1900;
    local.tm_mon = month - 1;
    local.tm_mday = day;
    local.tm_hour = hour;
    local.tm_min = minute;
    local.tm_isdst = -1;
    return local;
}

static int64_t epoch_of(struct tm local)
{
    time_t value = mktime(&local);
    assert(value > 0);
    return (int64_t)value;
}

static void test_defaults_and_validation(void)
{
    companion_pet_t pet;
    companion_pet_reset(&pet);
    assert(pet.satiety == 80 && pet.health == 100 && pet.mood == 80);
    assert(pet.hygiene == 100 && pet.food == 5 && pet.medicine == 2);
    assert(pet.stage == COMPANION_PET_STAGE_BABY);
    assert(companion_pet_valid(&pet));

    pet.satiety = 101;
    assert(!companion_pet_valid(&pet));
    companion_pet_sanitize(&pet);
    assert(pet.satiety == 100 && companion_pet_valid(&pet));

    pet.health = 0;
    assert(!companion_pet_valid(&pet));
    companion_pet_sanitize(&pet);
    assert(pet.health == 10 && companion_pet_valid(&pet));

    pet.stage = COMPANION_PET_STAGE_ADULT;
    assert(!companion_pet_valid(&pet));
    companion_pet_sanitize(&pet);
    assert(pet.stage == COMPANION_PET_STAGE_BABY);
}

static void test_time_decay_and_sleep(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);
    pet.last_update_epoch = base;

    assert(companion_pet_tick(&pet, 3600, false, true, base + 3600));
    assert(pet.satiety == 71); /* -9 per awake hour (three meals/day) */
    assert(pet.health == 100 && pet.hygiene == 98 && pet.mood == 80);
    assert(pet.last_update_epoch == base + 3600);
    assert(companion_pet_valid(&pet));

    companion_pet_reset(&pet);
    pet.last_update_epoch = base;
    assert(companion_pet_tick(&pet, 3600, true, true, base + 3600));
    assert(pet.satiety == 78); /* -2 per sleeping hour */
    assert(companion_pet_valid(&pet));

    companion_pet_reset(&pet);
    pet.satiety = 29;
    pet.last_update_epoch = base;
    companion_pet_tick(&pet, 7200, false, true, base + 7200);
    assert(pet.satiety == 11 && pet.mood == 79 && pet.hygiene == 96);

    companion_pet_reset(&pet);
    pet.last_update_epoch = base;
    assert(!companion_pet_tick(&pet, 3600, false, false, base + 3600));
    assert(pet.satiety == 80 && pet.last_update_epoch == base);
}

static void test_hunger_is_soft_and_legacy_starvation_cures(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);
    pet.satiety = 1;
    pet.last_update_epoch = base;

    companion_pet_tick(&pet, 400, false, true, base + 400);
    assert(pet.satiety == 0 && pet.hungry_since_epoch == base + 400);
    assert(!pet.sick);

    /* Hunger is a mood/energy signal now: no sickness and no health drain. */
    companion_pet_catch_up(&pet, false, true, base + 6 * 3600 + 400);
    assert(!pet.sick && pet.health == 100);
    companion_pet_catch_up(&pet, false, true, base + 30 * 3600);
    assert(!pet.sick && pet.health == 100);
    assert(companion_pet_vitality(&pet) == COMPANION_VITALITY_HUNGRY);
    assert(companion_pet_medicine(&pet, true, base + 30 * 3600) ==
           COMPANION_PET_ACTION_NOT_SICK);

    /* Legacy saves that are already sick from starvation are gently cured. */
    pet.sick = true;
    pet.sick_reason = COMPANION_PET_SICK_STARVATION;
    pet.health = 10;
    pet.last_update_epoch = base + 30 * 3600;
    assert(companion_pet_catch_up(&pet, false, true, base + 30 * 3600 + 1));
    assert(!pet.sick && pet.health >= 65);

    /* Medicine still cures other sicknesses and keeps its cooldown. */
    pet.sick = true;
    pet.sick_reason = COMPANION_PET_SICK_OVERFEED;
    pet.health = 10;
    pet.medicine = 1;
    pet.last_medicine_epoch = 0;
    int64_t treat = base + 30 * 3600 + 2;
    assert(companion_pet_medicine(&pet, true, treat) == COMPANION_PET_ACTION_OK);
    assert(!pet.sick && pet.health == 55 && pet.medicine == 0);
    pet.sick = true;
    pet.sick_reason = COMPANION_PET_SICK_OVERFEED;
    pet.medicine = 1;
    pet.last_medicine_epoch = treat;
    assert(companion_pet_medicine(&pet, true, treat + 60) ==
           COMPANION_PET_ACTION_COOLDOWN);
    assert(pet.medicine == 1);
}

static void test_overfeeding_is_deterministic(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);
    pet.satiety = 95;

    assert(companion_pet_feed(&pet, true, base) == COMPANION_PET_ACTION_OVERFED);
    assert(pet.food == 4 && pet.health == 90 && pet.mood == 75 && !pet.sick);
    assert(companion_pet_feed(&pet, true, base + 60) == COMPANION_PET_ACTION_COOLDOWN);
    assert(pet.food == 4);

    assert(companion_pet_feed(&pet, true, base + 600) == COMPANION_PET_ACTION_OVERFED);
    assert(pet.food == 3 && pet.sick && pet.sick_reason == COMPANION_PET_SICK_OVERFEED);
    assert(pet.health == 10);

    /* Repeated overfeeding inside one 2h window must not corrupt the record. */
    companion_pet_t repeat;
    companion_pet_reset(&repeat);
    repeat.satiety = 95;
    repeat.food = 20;
    for (int i = 0; i < 12; i++) {
        assert(companion_pet_feed(&repeat, true, base + i * 600) ==
               COMPANION_PET_ACTION_OVERFED);
        assert(repeat.overfeed_count <= 10);
        assert(companion_pet_valid(&repeat));
    }
    assert(repeat.overfeed_count == 10);
}

static void test_dirt_sickness_and_cleaning(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);
    pet.hygiene = 20;
    pet.last_update_epoch = base;

    companion_pet_tick(&pet, 1800, false, true, base + 1800);
    assert(pet.hygiene == 19 && pet.dirty_since_epoch == base + 1800 && !pet.sick);
    companion_pet_catch_up(&pet, false, true, base + 12 * 3600 + 1800);
    assert(pet.sick && pet.sick_reason == COMPANION_PET_SICK_DIRT);

    int64_t clean_at = base + 12 * 3600 + 1800;
    assert(companion_pet_clean(&pet, true, clean_at) == COMPANION_PET_ACTION_OK);
    assert(pet.hygiene >= 50 && !pet.sick && pet.dirty_since_epoch == 0);
    assert(pet.xp == 5);
    assert(companion_pet_clean(&pet, true, clean_at + 60) == COMPANION_PET_ACTION_COOLDOWN);

    /* Even hygiene 0 is cured by one successful clean. */
    companion_pet_t low;
    companion_pet_reset(&low);
    low.hygiene = 5;
    low.sick = true;
    low.sick_reason = COMPANION_PET_SICK_DIRT;
    assert(companion_pet_clean(&low, true, base) == COMPANION_PET_ACTION_OK);
    assert(low.hygiene == 55 && !low.sick &&
           low.sick_reason == COMPANION_PET_SICK_NONE);
}

static void test_care_rewards_and_cooldowns(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);

    assert(companion_pet_feed(&pet, true, base) == COMPANION_PET_ACTION_OK);
    assert(pet.satiety == 100 && pet.food == 4 && pet.xp == 5 && pet.mood == 81);
    assert(companion_pet_play(&pet, true, base + 1) == COMPANION_PET_ACTION_OK);
    assert(pet.mood == 96 && pet.satiety == 98 && pet.xp == 13);
    assert(companion_pet_clean(&pet, true, base + 2) == COMPANION_PET_ACTION_OK);
    assert(pet.xp == 18 && pet.mood == 99);
    assert(companion_pet_play(&pet, true, base + 3) == COMPANION_PET_ACTION_COOLDOWN);
    assert(companion_pet_feed(&pet, true, base + 4) == COMPANION_PET_ACTION_COOLDOWN);

    pet.food = 0;
    pet.last_fed_epoch = 0;
    assert(companion_pet_feed(&pet, true, base + 5) == COMPANION_PET_ACTION_NO_FOOD);
    assert(companion_pet_medicine(&pet, true, base + 5) == COMPANION_PET_ACTION_NOT_SICK);
    pet.sick = true;
    pet.sick_reason = COMPANION_PET_SICK_OVERFEED;
    pet.medicine = 0;
    assert(companion_pet_medicine(&pet, true, base + 5) == COMPANION_PET_ACTION_NO_MEDICINE);
}

static void test_focus_economy(void)
{
    /* Energetic pet (default satiety=80, mood=80, hygiene=100, !sick): +25 XP/round, +1 bonus food every 2nd round. */
    companion_pet_t pet;
    companion_pet_reset(&pet);
    assert(companion_pet_is_energetic(&pet));
    for (unsigned i = 0; i < 4; i++) companion_pet_on_focus_completed(&pet);
    assert(pet.focus_count == 4 && pet.food == 11 && pet.medicine == 3);
    assert(pet.xp == 100 && companion_pet_valid(&pet));

    /* Tired/hungry pet gets base reward (+20 XP, +1 food). */
    companion_pet_t tired;
    companion_pet_reset(&tired);
    tired.satiety = 20;
    assert(!companion_pet_is_energetic(&tired));
    bool bonus_food = true;
    assert(!companion_pet_on_focus_completed_ex(&tired, &bonus_food));
    assert(!bonus_food && tired.xp == 20 && tired.food == 6);

    /* On-time meal (satiety 30..45) and golden break-window bonuses. */
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t meal;
    companion_pet_reset(&meal);
    meal.satiety = 40;
    meal.mood = 50;
    assert(companion_pet_feed_ex(&meal, true, base, true) == COMPANION_PET_ACTION_OK);
    assert(meal.satiety == 90 && meal.mood == 60 && meal.xp == 8); /* +1 base +5 on-time +4 break */
    assert(companion_pet_play_ex(&meal, true, base + 1, true) == COMPANION_PET_ACTION_OK);
    assert(meal.satiety == 90 && meal.mood == 82 && meal.xp == 20); /* break play costs 0 satiety */
}

static void test_golden_is_not_lonely(void)
{
    companion_pet_t pet;
    companion_pet_reset(&pet);
    pet.stage = COMPANION_PET_STAGE_ADULT;
    pet.xp = 1500;
    pet.bond = COMPANION_PET_BOND_MAX;
    pet.last_interaction_epoch = 100000;
    assert(!companion_pet_is_lonely(&pet, true, 100000 + 24 * 3600));
}

static void test_daily_ration_and_focus_warmth(void)
{
    companion_pet_t pet;
    companion_pet_reset(&pet);
    uint8_t food_before = pet.food;
    companion_pet_roll_day(&pet, 20261125, 0); /* not a LUCKY_SNACK day */
    assert(pet.daily_quirk != COMPANION_PET_QUIRK_LUCKY_SNACK);
    assert(pet.food == food_before + COMPANION_PET_DAILY_RATION);

    pet.satiety = 10;
    pet.hungry_since_epoch = 12345;
    assert(companion_pet_focus_warmth(&pet));
    assert(pet.satiety == 10 + COMPANION_PET_FOCUS_WARMTH);
    assert(pet.hungry_since_epoch == 0);
    assert(!companion_pet_focus_warmth(&pet)); /* already out of hunger */
}

static void test_growth_requires_age_and_xp(void)
{
    companion_pet_t pet;
    companion_pet_reset(&pet);
    companion_pet_roll_day(&pet, 20261125, 0);
    assert(pet.born_day == 20261125 && pet.age_days == 0);

    int64_t born_epoch = epoch_of(make_local(2026, 11, 25, 10, 0));
    pet.last_update_epoch = born_epoch;
    companion_pet_catch_up(&pet, false, true, born_epoch + 3 * 86400);
    assert(pet.age_days == 3);
    companion_pet_roll_day(&pet, 20261128, 3);
    assert(pet.age_days == 3); /* catch-up and timer rollover cannot double-count */
    companion_pet_roll_day(&pet, 20261124, -1);
    assert(pet.age_days == 3 && pet.born_day == 20261125);

    pet.xp = 60;
    companion_pet_roll_day(&pet, 20261128, 0);
    assert(pet.stage == COMPANION_PET_STAGE_CHILD);
    companion_pet_roll_day(&pet, 20261126, 1);
    assert(pet.stage == COMPANION_PET_STAGE_CHILD);

    pet.xp = 220;
    assert(pet.stage == COMPANION_PET_STAGE_CHILD);
    companion_pet_roll_day(&pet, 20261128, 3);
    assert(pet.stage == COMPANION_PET_STAGE_TEEN);

    pet.xp = 550;
    assert(pet.stage == COMPANION_PET_STAGE_TEEN);
    companion_pet_roll_day(&pet, 20261202, 7);
    assert(pet.stage == COMPANION_PET_STAGE_ADULT);
    assert(companion_pet_age_days(&pet, 20261203) == 8);
    assert(companion_pet_valid(&pet));

    companion_pet_reset(&pet);
    pet.born_day = 20261125;
    pet.age_days = 30;
    companion_pet_sanitize(&pet);
    assert(pet.stage == COMPANION_PET_STAGE_BABY);
}

static void test_offline_cap_and_night_sleep(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t short_gap;
    companion_pet_t long_gap;
    companion_pet_reset(&short_gap);
    companion_pet_reset(&long_gap);
    short_gap.last_update_epoch = base;
    long_gap.last_update_epoch = base;

    companion_pet_catch_up(&short_gap, false, true, base + 48 * 3600);
    companion_pet_catch_up(&long_gap, false, true, base + 72 * 3600);
    assert(short_gap.satiety == long_gap.satiety);
    assert(short_gap.hygiene == long_gap.hygiene);
    assert(short_gap.mood == long_gap.mood);
    assert(long_gap.age_days == 3 && short_gap.age_days == 2);
    assert(!short_gap.sick && short_gap.health == 100); /* hunger is soft, never lethal */

    companion_pet_t night;
    companion_pet_reset(&night);
    night.last_update_epoch = epoch_of(make_local(2026, 11, 25, 21, 0));
    companion_pet_catch_up(&night, false, true, night.last_update_epoch + 2 * 3600);
    assert(night.satiety == 69); /* local 21:00–23:00: one awake (-9) + one sleep (-2) hour */
}

static void test_actions_require_valid_time(void)
{
    companion_pet_t pet;
    companion_pet_reset(&pet);
    assert(companion_pet_feed(&pet, false, 0) == COMPANION_PET_ACTION_NO_TIME);
    assert(companion_pet_medicine(&pet, false, 0) == COMPANION_PET_ACTION_NO_TIME);
    assert(companion_pet_play(&pet, false, 0) == COMPANION_PET_ACTION_NO_TIME);
    assert(companion_pet_clean(&pet, false, 0) == COMPANION_PET_ACTION_NO_TIME);
    assert(pet.food == 5 && pet.medicine == 2 && pet.xp == 0);

    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    pet.last_update_epoch = base + 3600;
    assert(companion_pet_feed(&pet, true, base) == COMPANION_PET_ACTION_NO_TIME);
    assert(!companion_pet_catch_up(&pet, false, true, base));
    assert(pet.last_update_epoch == base + 3600); /* rewind does not move baseline */
    assert(companion_pet_feed(&pet, true, base + 3601) == COMPANION_PET_ACTION_OK);
}

static void test_sickness_timestamps_and_mood_carry(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);
    pet.satiety = 1;
    pet.last_update_epoch = base;

    /* Setting the starvation timestamp alone is a state change worth saving. */
    assert(companion_pet_tick(&pet, 400, false, true, base + 400));
    assert(pet.satiety == 0 && pet.hungry_since_epoch == base + 400);

    /* Leftover mood decay time must not follow into the next bad spell. */
    companion_pet_reset(&pet);
    pet.last_update_epoch = base;
    pet.mood_carry_seconds = 7000;
    companion_pet_tick(&pet, 3600, false, true, base + 3600);
    assert(pet.mood == 80 && pet.mood_carry_seconds == 0);
    pet.satiety = 29;
    companion_pet_tick(&pet, 200, false, true, base + 3800);
    assert(pet.mood == 80);
}

static void test_rebase_future_timestamps(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);
    pet.last_update_epoch = base + 3600;
    pet.last_fed_epoch = base + 7200;
    pet.hungry_since_epoch = base + 100;

    assert(companion_pet_rebase_future(&pet, base));
    assert(pet.last_update_epoch == base);
    assert(pet.last_fed_epoch == base);
    assert(pet.hungry_since_epoch == base);
    assert(!companion_pet_rebase_future(&pet, base));
    assert(!companion_pet_rebase_future(&pet, 0));
}

static void test_phase2_bond_personality_quirk_and_fatigue(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);

    /* Lonely triggers after 3.5h without interaction, cleared by interaction. */
    companion_pet_note_interaction(&pet, true, base);
    assert(!companion_pet_is_lonely(&pet, true, base + 3 * 3600));
    assert(companion_pet_is_lonely(&pet, true, base + COMPANION_PET_LONELY_SECONDS));

    /* Reunion (>= 8h) doubles bond gain on the next interaction. */
    uint16_t bond_before = pet.bond;
    assert(companion_pet_play(&pet, true, base + 9 * 3600) == COMPANION_PET_ACTION_OK);
    assert(pet.bond == bond_before + 12u); /* 6 * 2 reunion bonus */
    assert(!companion_pet_is_lonely(&pet, true, base + 9 * 3600 + 60));

    /* Daily quirk rolls once per day; LUCKY_SNACK grants +1 food. */
    companion_pet_t qpet;
    companion_pet_reset(&qpet);
    int32_t lucky_day = 20261124; /* 20261124 % 4 == 0 -> quirk 1 (LUCKY_SNACK) */
    uint8_t food_before = qpet.food;
    companion_pet_roll_day(&qpet, lucky_day, 0);
    assert(qpet.daily_quirk == COMPANION_PET_QUIRK_LUCKY_SNACK);
    assert(qpet.food == food_before + 4u); /* 3 daily ration + 1 lucky snack */
    companion_pet_roll_day(&qpet, lucky_day, 0);
    assert(qpet.food == food_before + 4u); /* idempotent same day */

    /* Adult personality lock-in: Night Owl when night_focus_count >= 4. */
    companion_pet_t owl;
    companion_pet_reset(&owl);
    owl.born_day = 20261118;
    owl.xp = 550;
    owl.night_focus_count = 4;
    companion_pet_roll_day(&owl, 20261125, 7);
    assert(owl.stage == COMPANION_PET_STAGE_ADULT);
    assert(owl.personality == COMPANION_PET_PERSONALITY_NIGHT_OWL);
    /* Night Owl is immune to late-night fatigue cold. */
    companion_pet_note_night_focus(&owl);
    companion_pet_note_night_focus(&owl);
    assert(!owl.sick);

    /* Non-Night-Owl catches fatigue cold after 2 late-night focuses, cured by 6h sleep. */
    companion_pet_t tired;
    companion_pet_reset(&tired);
    tired.last_update_epoch = base;
    companion_pet_note_night_focus(&tired);
    assert(!tired.sick);
    companion_pet_note_night_focus(&tired);
    assert(tired.sick && tired.sick_reason == COMPANION_PET_SICK_FATIGUE);
    companion_pet_tick(&tired, 6 * 3600, true, true, base + 6 * 3600);
    assert(!tired.sick && tired.sick_reason == COMPANION_PET_SICK_NONE && tired.health >= 65);
    assert(companion_pet_valid(&tired));

    /* Goal-met bonus grants +15 XP, +1 food, +5 bond. */
    uint32_t xp_b = tired.xp;
    uint8_t food_b = tired.food;
    uint16_t bond_b = tired.bond;
    companion_pet_on_goal_met(&tired);
    assert(tired.xp == xp_b + 15u && tired.food == food_b + 1u && tired.bond == bond_b + 5u);
    assert(companion_pet_valid(&tired));

    /* Balance Sheet alignment: daily bond cap 30, Scholar +5 XP, Foodie -20%, Cuddly -25% CD. */
    companion_pet_t cap;
    companion_pet_reset(&cap);
    for (int i = 0; i < 12; i++) companion_pet_on_goal_met(&cap);
    assert(cap.bond == COMPANION_PET_BOND_DAILY_CAP);
    companion_pet_roll_day(&cap, 20261126, 1);
    companion_pet_on_goal_met(&cap);
    assert(cap.bond == COMPANION_PET_BOND_DAILY_CAP + 5u);

    companion_pet_t sch;
    companion_pet_reset(&sch);
    sch.personality = COMPANION_PET_PERSONALITY_SCHOLAR;
    sch.satiety = 40; /* avoid energetic bonus */
    uint32_t sch_xp = sch.xp;
    companion_pet_on_focus_completed(&sch);
    assert(sch.xp == sch_xp + 25u); /* 20 base + 5 scholar */

    companion_pet_t cud;
    companion_pet_reset(&cud);
    cud.personality = COMPANION_PET_PERSONALITY_CUDDLY;
    cud.last_update_epoch = base;
    assert(companion_pet_play(&cud, true, base) == COMPANION_PET_ACTION_OK);
    assert(companion_pet_play(&cud, true, base + 1300) == COMPANION_PET_ACTION_COOLDOWN);
    assert(companion_pet_play(&cud, true, base + 1350) == COMPANION_PET_ACTION_OK);
    assert(companion_pet_clean(&cud, true, base) == COMPANION_PET_ACTION_OK);
    assert(companion_pet_clean(&cud, true, base + 2600) == COMPANION_PET_ACTION_COOLDOWN);
    assert(companion_pet_clean(&cud, true, base + 2700) == COMPANION_PET_ACTION_OK);

    /* Stage 4 Golden requires ADULT + 1500 XP + max 1000 bond. */
    companion_pet_t gld;
    companion_pet_reset(&gld);
    gld.stage = COMPANION_PET_STAGE_ADULT;
    gld.xp = 1500;
    gld.bond = 999;
    assert(!companion_pet_is_golden(&gld));
    gld.bond = 1000;
    assert(companion_pet_is_golden(&gld));
}

static void test_bond_raises_proximity_threshold(void)
{
    int64_t base = epoch_of(make_local(2026, 11, 25, 10, 0));
    companion_pet_t pet;
    companion_pet_reset(&pet);

    /* Fresh pet (bond 0) keeps the shipped 3.5h base: turning the mechanism on
     * must be a no-op before any bond is earned. */
    pet.bond = 0;
    assert(companion_pet_proximity_threshold_seconds(&pet) == COMPANION_PET_LONELY_SECONDS);

    /* Multiplier is 1 + bond/1000 * K, with K = 80%, integer-only. */
    pet.bond = COMPANION_PET_BOND_MAX / 2u;  /* 500 -> x1.40 */
    assert(companion_pet_proximity_threshold_seconds(&pet) == 17640u);
    pet.bond = COMPANION_PET_BOND_MAX;       /* 1000 -> x1.80 */
    assert(companion_pet_proximity_threshold_seconds(&pet) == 22680u);

    /* The raised threshold actually defers loneliness. */
    companion_pet_note_interaction(&pet, true, base);
    assert(!companion_pet_is_lonely(&pet, true, base + COMPANION_PET_LONELY_SECONDS));
    assert(!companion_pet_is_lonely(&pet, true, base + 22679));
    assert(companion_pet_is_lonely(&pet, true, base + 22680));

    /* Salience rises linearly toward the effective threshold and saturates. */
    pet.bond = 0;
    assert(companion_pet_approach_salience(&pet, true, base + 6300) == 50u);
    assert(companion_pet_approach_salience(&pet, true, base + COMPANION_PET_LONELY_SECONDS) == 100u);
    assert(companion_pet_approach_salience(&pet, true, base + 99 * 3600) == 100u);

    /* No valid time, no interaction history, or a golden pet -> no drive. */
    assert(companion_pet_approach_salience(&pet, false, base + 3600) == 0u);
    companion_pet_t virgin;
    companion_pet_reset(&virgin);
    assert(companion_pet_approach_salience(&virgin, true, base) == 0u);

    /* Bond is clamped so a corrupt blob cannot explode the threshold. */
    pet.bond = 60000u;
    assert(companion_pet_proximity_threshold_seconds(&pet) == 22680u);
}

int main(void)
{
    test_defaults_and_validation();
    test_time_decay_and_sleep();
    test_hunger_is_soft_and_legacy_starvation_cures();
    test_golden_is_not_lonely();
    test_daily_ration_and_focus_warmth();
    test_overfeeding_is_deterministic();
    test_dirt_sickness_and_cleaning();
    test_care_rewards_and_cooldowns();
    test_focus_economy();
    test_growth_requires_age_and_xp();
    test_offline_cap_and_night_sleep();
    test_actions_require_valid_time();
    test_sickness_timestamps_and_mood_carry();
    test_rebase_future_timestamps();
    test_phase2_bond_personality_quirk_and_fatigue();
    test_bond_raises_proximity_threshold();
    puts("companion pet tests passed");
    return 0;
}
