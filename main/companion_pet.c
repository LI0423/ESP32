#include "companion_pet.h"

#include <string.h>
#include <time.h>
#include "companion_schedule.h"

static uint8_t clamp_u8(int value)
{
    if (value < 0) return 0;
    if (value > 100) return 100;
    return (uint8_t)value;
}

static uint32_t clamp_xp(uint32_t value)
{
    return value > COMPANION_PET_XP_MAX ? COMPANION_PET_XP_MAX : value;
}

static companion_pet_stage_t stage_for(const companion_pet_t *pet)
{
    if (pet->age_days >= 7 && pet->xp >= 550) return COMPANION_PET_STAGE_ADULT;
    if (pet->age_days >= 3 && pet->xp >= 220) return COMPANION_PET_STAGE_TEEN;
    if (pet->age_days >= 1 && pet->xp >= 60) return COMPANION_PET_STAGE_CHILD;
    return COMPANION_PET_STAGE_BABY;
}

static uint16_t clamp_bond(uint32_t value)
{
    return value > COMPANION_PET_BOND_MAX ? (uint16_t)COMPANION_PET_BOND_MAX : (uint16_t)value;
}

static void add_bond(companion_pet_t *pet, uint16_t amount, bool reunion)
{
    if (!pet || amount == 0) return;
    if (reunion) pet->reunion_used_today = true;
    uint32_t gain = reunion ? (uint32_t)amount * 2u : (uint32_t)amount;
    if (pet->bond_gained_today >= COMPANION_PET_BOND_DAILY_CAP) return;
    uint32_t room = COMPANION_PET_BOND_DAILY_CAP - (uint32_t)pet->bond_gained_today;
    if (gain > room) gain = room;
    pet->bond_gained_today = (uint8_t)(pet->bond_gained_today + gain);
    pet->bond = clamp_bond((uint32_t)pet->bond + gain);
}

static bool is_reunion(const companion_pet_t *pet, bool time_valid, int64_t now_epoch)
{
    return pet && !pet->reunion_used_today && time_valid && pet->last_interaction_epoch > 0 &&
           now_epoch > pet->last_interaction_epoch &&
           (uint64_t)(now_epoch - pet->last_interaction_epoch) >= COMPANION_PET_REUNION_SECONDS;
}

static companion_pet_personality_t derive_personality(const companion_pet_t *pet)
{
    if (pet->night_focus_count >= 4u) return COMPANION_PET_PERSONALITY_NIGHT_OWL;
    if (pet->feed_count > pet->focus_count && pet->feed_count >= pet->care_count)
        return COMPANION_PET_PERSONALITY_FOODIE;
    if (pet->care_count > pet->focus_count && pet->care_count > pet->feed_count)
        return COMPANION_PET_PERSONALITY_CUDDLY;
    return COMPANION_PET_PERSONALITY_SCHOLAR;
}

static void update_stage(companion_pet_t *pet)
{
    if (!pet) return;
    pet->stage = (uint8_t)stage_for(pet);
    if (pet->stage == COMPANION_PET_STAGE_ADULT &&
        pet->personality == COMPANION_PET_PERSONALITY_NONE) {
        pet->personality = (uint8_t)derive_personality(pet);
    }
}

static void make_sick(companion_pet_t *pet, uint8_t reason)
{
    if (!pet || pet->sick) return;
    pet->sick = true;
    pet->sick_reason = reason;
    if (pet->health > 10) pet->health = 10;
}

static bool epoch_valid_or_zero(int64_t epoch)
{
    return epoch == 0 || (companion_time_plausible(epoch) && epoch <= COMPANION_PET_EPOCH_MAX);
}

static bool cooldown_active(int64_t last_epoch, int64_t now_epoch, uint32_t seconds)
{
    return last_epoch > 0 && (now_epoch < last_epoch ||
           (uint64_t)(now_epoch - last_epoch) < seconds);
}

static bool action_time_ready(const companion_pet_t *pet, bool time_valid, int64_t now_epoch)
{
    return time_valid && companion_time_plausible(now_epoch) &&
           now_epoch <= COMPANION_PET_EPOCH_MAX &&
           (pet->last_update_epoch == 0 || now_epoch >= pet->last_update_epoch);
}

void companion_pet_reset(companion_pet_t *pet)
{
    if (!pet) return;
    memset(pet, 0, sizeof(*pet));
    pet->satiety = 80;
    pet->health = 100;
    pet->mood = 80;
    pet->hygiene = 100;
    pet->food = 5;
    pet->medicine = 2;
}

bool companion_pet_valid(const companion_pet_t *pet)
{
    if (!pet) return false;
    if (pet->satiety > 100 || pet->health > 100 || pet->health < 10 ||
        pet->mood > 100 || pet->hygiene > 100)
        return false;
    if (pet->food > COMPANION_PET_FOOD_MAX || pet->medicine > COMPANION_PET_MEDICINE_MAX)
        return false;
    if (pet->xp > COMPANION_PET_XP_MAX || pet->focus_count > COMPANION_PET_XP_MAX)
        return false;
    if (pet->born_day != 0 &&
        (pet->born_day < 19700101 || pet->born_day > 21001231 ||
         companion_day_key_gap(pet->born_day, pet->born_day) != 0))
        return false;
    if (pet->age_days > 36500 || pet->stage != (uint8_t)stage_for(pet))
        return false;
    if (pet->sick_reason > COMPANION_PET_SICK_FATIGUE)
        return false;
    if (pet->sick && pet->sick_reason == COMPANION_PET_SICK_NONE) return false;
    if (!pet->sick && pet->sick_reason != COMPANION_PET_SICK_NONE) return false;
    if (pet->overfeed_count > 10)
        return false;
    if (pet->bond > COMPANION_PET_BOND_MAX)
        return false;
    if (pet->personality > COMPANION_PET_PERSONALITY_NIGHT_OWL)
        return false;
    if (pet->daily_quirk > COMPANION_PET_QUIRK_STUDY_SPARK)
        return false;
    if (pet->quirk_day != 0 &&
        (pet->quirk_day < 19700101 || pet->quirk_day > 21001231 ||
         companion_day_key_gap(pet->quirk_day, pet->quirk_day) != 0))
        return false;
    if (!epoch_valid_or_zero(pet->last_fed_epoch) ||
        !epoch_valid_or_zero(pet->last_medicine_epoch) ||
        !epoch_valid_or_zero(pet->last_played_epoch) ||
        !epoch_valid_or_zero(pet->last_cleaned_epoch) ||
        !epoch_valid_or_zero(pet->last_update_epoch) ||
        !epoch_valid_or_zero(pet->hungry_since_epoch) ||
        !epoch_valid_or_zero(pet->dirty_since_epoch) ||
        !epoch_valid_or_zero(pet->overfeed_window_epoch) ||
        !epoch_valid_or_zero(pet->last_interaction_epoch))
        return false;
    if (pet->satiety_carry_seconds >= 1800 || pet->health_carry_seconds >= 3600 ||
        pet->hygiene_carry_seconds >= 7200 || pet->mood_carry_seconds >= 7200)
        return false;
    return true;
}

void companion_pet_sanitize(companion_pet_t *pet)
{
    if (!pet) return;
    pet->satiety = pet->satiety > 100 ? 100 : pet->satiety;
    pet->health = pet->health > 100 ? 100 : pet->health;
    if (pet->health < 10) pet->health = 10;
    pet->mood = pet->mood > 100 ? 100 : pet->mood;
    pet->hygiene = pet->hygiene > 100 ? 100 : pet->hygiene;
    if (pet->food > COMPANION_PET_FOOD_MAX) pet->food = COMPANION_PET_FOOD_MAX;
    if (pet->medicine > COMPANION_PET_MEDICINE_MAX) pet->medicine = COMPANION_PET_MEDICINE_MAX;
    pet->xp = clamp_xp(pet->xp);
    if (pet->focus_count > COMPANION_PET_XP_MAX) pet->focus_count = COMPANION_PET_XP_MAX;
    if (pet->born_day < 0 || pet->born_day > 21001231 ||
        companion_day_key_gap(pet->born_day, pet->born_day) != 0)
        pet->born_day = 0;
    if (pet->age_days > 36500) pet->age_days = 36500;
    if (pet->sick_reason > COMPANION_PET_SICK_FATIGUE) pet->sick_reason = COMPANION_PET_SICK_NONE;
    if (!pet->sick) pet->sick_reason = COMPANION_PET_SICK_NONE;
    else if (pet->sick_reason == COMPANION_PET_SICK_NONE)
        pet->sick_reason = COMPANION_PET_SICK_STARVATION;
    if (pet->overfeed_count > 10) pet->overfeed_count = 10;
    if (pet->bond > COMPANION_PET_BOND_MAX) pet->bond = COMPANION_PET_BOND_MAX;
    if (pet->personality > COMPANION_PET_PERSONALITY_NIGHT_OWL)
        pet->personality = COMPANION_PET_PERSONALITY_NONE;
    if (pet->daily_quirk > COMPANION_PET_QUIRK_STUDY_SPARK)
        pet->daily_quirk = COMPANION_PET_QUIRK_NONE;
    if (pet->quirk_day < 0 || pet->quirk_day > 21001231 ||
        companion_day_key_gap(pet->quirk_day, pet->quirk_day) != 0)
        pet->quirk_day = 0;
    if (pet->last_fed_epoch < 0) pet->last_fed_epoch = 0;
    if (pet->last_medicine_epoch < 0) pet->last_medicine_epoch = 0;
    if (pet->last_played_epoch < 0) pet->last_played_epoch = 0;
    if (pet->last_cleaned_epoch < 0) pet->last_cleaned_epoch = 0;
    if (pet->last_update_epoch < 0) pet->last_update_epoch = 0;
    if (pet->hungry_since_epoch < 0) pet->hungry_since_epoch = 0;
    if (pet->dirty_since_epoch < 0) pet->dirty_since_epoch = 0;
    if (pet->overfeed_window_epoch < 0) pet->overfeed_window_epoch = 0;
    if (pet->last_interaction_epoch < 0) pet->last_interaction_epoch = 0;
    if (pet->satiety_carry_seconds >= 1800) pet->satiety_carry_seconds = 0;
    if (pet->health_carry_seconds >= 3600) pet->health_carry_seconds = 0;
    if (pet->hygiene_carry_seconds >= 7200) pet->hygiene_carry_seconds = 0;
    if (pet->mood_carry_seconds >= 7200) pet->mood_carry_seconds = 0;
    update_stage(pet);
}

bool companion_pet_rebase_future(companion_pet_t *pet, int64_t now_epoch)
{
    if (!pet || !companion_time_plausible(now_epoch) ||
        now_epoch > COMPANION_PET_EPOCH_MAX) return false;
    bool changed = false;
#define REBASE_FUTURE(field) \
    do { if (pet->field > now_epoch) { pet->field = now_epoch; changed = true; } } while (0)
    REBASE_FUTURE(last_fed_epoch);
    REBASE_FUTURE(last_medicine_epoch);
    REBASE_FUTURE(last_played_epoch);
    REBASE_FUTURE(last_cleaned_epoch);
    REBASE_FUTURE(last_update_epoch);
    REBASE_FUTURE(hungry_since_epoch);
    REBASE_FUTURE(dirty_since_epoch);
    REBASE_FUTURE(overfeed_window_epoch);
    REBASE_FUTURE(last_interaction_epoch);
#undef REBASE_FUTURE
    return changed;
}

static void roll_daily_quirk(companion_pet_t *pet, int32_t today)
{
    if (!pet || today <= 0 || pet->quirk_day == today) return;
    pet->quirk_day = today;
    pet->night_focus_tonight = 0;
    pet->bond_gained_today = 0;
    pet->reunion_used_today = false;
    /* A gentle daily baseline: enough for three meals without requiring focus.
     * Focus fruit is surplus/growth, not a survival gate. */
    if (pet->food > COMPANION_PET_FOOD_MAX - COMPANION_PET_DAILY_RATION)
        pet->food = COMPANION_PET_FOOD_MAX;
    else
        pet->food += COMPANION_PET_DAILY_RATION;
    /* Deterministic daily quirk from calendar day: 1..4. */
    uint8_t q = (uint8_t)(1u + ((uint32_t)today % 4u));
    pet->daily_quirk = q;
    if (q == COMPANION_PET_QUIRK_LUCKY_SNACK && pet->food < COMPANION_PET_FOOD_MAX) {
        pet->food++;
    }
}

void companion_pet_roll_day(companion_pet_t *pet, int32_t today, int gap_days)
{
    (void)gap_days; /* Age is derived from born_day, never incrementally added. */
    if (!pet || today <= 0 || companion_day_key_gap(today, today) != 0) return;
    roll_daily_quirk(pet, today);
    if (pet->born_day == 0) {
        pet->born_day = today;
        pet->age_days = 0;
        update_stage(pet);
        return;
    }
    int age = companion_day_key_gap(pet->born_day, today);
    if (age < 0) return; /* Backward clock/day correction does not change age. */
    pet->age_days = age > 36500 ? 36500u : (uint32_t)age;
    update_stage(pet);
}

uint32_t companion_pet_age_days(const companion_pet_t *pet, int32_t today)
{
    if (!pet || pet->born_day == 0 || today <= 0) return 0;
    int gap = companion_day_key_gap(pet->born_day, today);
    return gap > 0 ? (uint32_t)gap : 0;
}

bool companion_pet_tick(companion_pet_t *pet, uint32_t elapsed_seconds, bool sleeping,
                        bool time_valid, int64_t now_epoch)
{
    if (!pet || elapsed_seconds == 0 || !time_valid ||
        !companion_time_plausible(now_epoch) || now_epoch > COMPANION_PET_EPOCH_MAX) return false;
    if (elapsed_seconds > COMPANION_PET_OFFLINE_MAX_SECONDS)
        elapsed_seconds = COMPANION_PET_OFFLINE_MAX_SECONDS;

    uint8_t satiety_before = pet->satiety;
    uint8_t health_before = pet->health;
    uint8_t mood_before = pet->mood;
    uint8_t hygiene_before = pet->hygiene;
    bool sick_before = pet->sick;
    uint8_t stage_before = pet->stage;
    int64_t hungry_since_before = pet->hungry_since_epoch;
    int64_t dirty_since_before = pet->dirty_since_epoch;

    /* Keep the old baseline during a backward clock correction; resume once it catches up. */
    if (pet->last_update_epoch > 0 && now_epoch < pet->last_update_epoch) {
        return false;
    }

    /* Zero-guilt migration: hunger no longer causes sickness. Clear a legacy
     * starvation illness and restore a gentle health floor on the next update. */
    if (pet->sick && pet->sick_reason == COMPANION_PET_SICK_STARVATION) {
        pet->sick = false;
        pet->sick_reason = COMPANION_PET_SICK_NONE;
        if (pet->health < 65) pet->health = 65;
    }

    pet->satiety_carry_seconds += elapsed_seconds;
    /* Three-meals-a-day rhythm: awake -9/h (400s), Foodie -20% (500s / -7.2/h), Cozy Day (480s). */
    uint32_t satiety_period = sleeping ? 1800u : 400u;
    if (pet->personality == COMPANION_PET_PERSONALITY_FOODIE) {
        satiety_period = sleeping ? 2250u : 500u;
    } else if (!sleeping && pet->daily_quirk == COMPANION_PET_QUIRK_COZY_DAY) {
        satiety_period = 480u;
    }
    bool reached_zero = false;
    uint32_t zero_remaining = 0;
    while (pet->satiety_carry_seconds >= satiety_period) {
        pet->satiety_carry_seconds -= satiety_period;
        if (pet->satiety > 0) {
            pet->satiety--;
            if (pet->satiety == 0) {
                reached_zero = true;
                zero_remaining = pet->satiety_carry_seconds;
            }
        }
    }
    if (pet->satiety == 0) {
        if (reached_zero || pet->hungry_since_epoch == 0) {
            uint32_t remainder = reached_zero ? zero_remaining
                : pet->satiety_carry_seconds % satiety_period;
            pet->hungry_since_epoch = now_epoch - (int64_t)remainder;
        }
    } else {
        pet->hungry_since_epoch = 0;
    }

    pet->health_carry_seconds += elapsed_seconds;
    while (pet->health_carry_seconds >= 3600u) {
        pet->health_carry_seconds -= 3600u;
        if (!pet->sick && pet->satiety > 40 && pet->health < 100) {
            pet->health++;
        }
    }

    pet->hygiene_carry_seconds += elapsed_seconds;
    uint32_t hygiene_period = sleeping ? 7200u : 1800u;
    while (pet->hygiene_carry_seconds >= hygiene_period) {
        pet->hygiene_carry_seconds -= hygiene_period;
        if (pet->hygiene > 0) pet->hygiene--;
    }
    if (pet->hygiene < 20) {
        if (pet->dirty_since_epoch == 0) pet->dirty_since_epoch = now_epoch;
        if (now_epoch >= pet->dirty_since_epoch &&
            (uint64_t)(now_epoch - pet->dirty_since_epoch) >= 12u * 60u * 60u)
            make_sick(pet, COMPANION_PET_SICK_DIRT);
    } else if (pet->hygiene >= 40) {
        pet->dirty_since_epoch = 0;
    }

    if ((pet->satiety < 30 || pet->sick) && pet->mood > 0) {
        pet->mood_carry_seconds += elapsed_seconds;
        while (pet->mood_carry_seconds >= 7200u) {
            pet->mood_carry_seconds -= 7200u;
            if (pet->mood > 0) pet->mood--;
        }
    } else {
        /* Do not carry leftover decay time into the next bad spell. */
        pet->mood_carry_seconds = 0;
    }
    if (sleeping && pet->sick && pet->sick_reason == COMPANION_PET_SICK_FATIGUE) {
        pet->sleep_recovery_seconds += elapsed_seconds;
        if (pet->sleep_recovery_seconds >= 6u * 3600u) {
            pet->sick = false;
            pet->sick_reason = COMPANION_PET_SICK_NONE;
            pet->sleep_recovery_seconds = 0;
            if (pet->health < 65) pet->health = 65;
        }
    } else if (!sleeping) {
        pet->sleep_recovery_seconds = 0;
    }

    pet->last_update_epoch = now_epoch;
    update_stage(pet);
    return satiety_before != pet->satiety || health_before != pet->health ||
           mood_before != pet->mood || hygiene_before != pet->hygiene ||
           sick_before != pet->sick || stage_before != pet->stage ||
           hungry_since_before != pet->hungry_since_epoch ||
           dirty_since_before != pet->dirty_since_epoch;
}

static bool sleeping_at(int64_t epoch, bool fallback)
{
    time_t value = (time_t)epoch;
    struct tm local = {0};
    if (!localtime_r(&value, &local)) return fallback;
    return !companion_is_work_hours_minute(companion_local_minute_of_day(&local));
}

static int64_t next_sleep_boundary(int64_t epoch)
{
    time_t value = (time_t)epoch;
    struct tm local = {0};
    if (!localtime_r(&value, &local)) return epoch + 900;
    struct tm boundary = local;
    boundary.tm_min = 0;
    boundary.tm_sec = 0;
    boundary.tm_isdst = -1;
    if (local.tm_hour < 8) {
        boundary.tm_hour = 8;
    } else if (local.tm_hour >= 22) {
        boundary.tm_hour = 8;
        boundary.tm_mday += 1;
    } else {
        boundary.tm_hour = 22;
    }
    time_t target = mktime(&boundary);
    return target > value ? (int64_t)target : epoch + 900;
}

static void update_age_from_epoch(companion_pet_t *pet, int64_t now_epoch)
{
    time_t value = (time_t)now_epoch;
    struct tm local = {0};
    if (!localtime_r(&value, &local)) return;
    int32_t today = companion_local_day_key(&local);
    if (pet->born_day == 0) {
        companion_pet_roll_day(pet, today, 0);
        return;
    }
    int gap = companion_day_key_gap(pet->born_day, today);
    if (gap > 0) companion_pet_roll_day(pet, today, gap);
}

bool companion_pet_catch_up(companion_pet_t *pet, bool sleeping, bool time_valid,
                            int64_t now_epoch)
{
    if (!pet) return false;
    if (!time_valid || !companion_time_plausible(now_epoch) ||
        now_epoch > COMPANION_PET_EPOCH_MAX) return false;
    if (pet->last_update_epoch > 0 && now_epoch < pet->last_update_epoch) return false;
    if (pet->last_update_epoch == 0 || now_epoch == pet->last_update_epoch) {
        pet->last_update_epoch = now_epoch;
        if (pet->born_day != 0) return false;
        uint8_t stage_before = pet->stage;
        update_age_from_epoch(pet, now_epoch);
        return stage_before != pet->stage || pet->born_day != 0;
    }
    uint8_t stage_before = pet->stage;
    int32_t born_before = pet->born_day;
    if (pet->born_day == 0) update_age_from_epoch(pet, pet->last_update_epoch);
    uint64_t remaining = (uint64_t)(now_epoch - pet->last_update_epoch);
    if (remaining > COMPANION_PET_OFFLINE_MAX_SECONDS)
        remaining = COMPANION_PET_OFFLINE_MAX_SECONDS;
    bool changed = false;
    int64_t boundary = next_sleep_boundary(pet->last_update_epoch);
    while (remaining > 0) {
        uint32_t chunk = remaining > 900u ? 900u : (uint32_t)remaining;
        if (boundary > pet->last_update_epoch &&
            (uint64_t)(boundary - pet->last_update_epoch) < chunk)
            chunk = (uint32_t)(boundary - pet->last_update_epoch);
        int64_t chunk_epoch = pet->last_update_epoch + (int64_t)chunk;
        changed = companion_pet_tick(pet, chunk,
                                     sleeping_at(pet->last_update_epoch, sleeping),
                                     true, chunk_epoch) || changed;
        remaining -= chunk;
        if (chunk_epoch >= boundary) boundary = next_sleep_boundary(chunk_epoch);
    }
    update_age_from_epoch(pet, now_epoch);
    changed = changed || stage_before != pet->stage || born_before != pet->born_day;
    pet->last_update_epoch = now_epoch;
    return changed;
}

companion_pet_action_result_t companion_pet_feed_ex(companion_pet_t *pet, bool time_valid,
                                                     int64_t now_epoch, bool in_break)
{
    if (!pet) return COMPANION_PET_ACTION_NO_FOOD;
    if (!action_time_ready(pet, time_valid, now_epoch))
        return COMPANION_PET_ACTION_NO_TIME;
    if (pet->food == 0) return COMPANION_PET_ACTION_NO_FOOD;
    if (cooldown_active(pet->last_fed_epoch, now_epoch,
                        COMPANION_PET_FEED_COOLDOWN_SECONDS))
        return COMPANION_PET_ACTION_COOLDOWN;

    bool reunion = is_reunion(pet, time_valid, now_epoch);
    pet->food--;
    pet->last_fed_epoch = now_epoch;
    pet->last_interaction_epoch = now_epoch;
    if (pet->feed_count < UINT16_MAX) pet->feed_count++;
    if (pet->satiety > 85) {
        if (pet->overfeed_window_epoch == 0 || now_epoch < pet->overfeed_window_epoch ||
            (uint64_t)(now_epoch - pet->overfeed_window_epoch) > 7200u) {
            pet->overfeed_window_epoch = now_epoch;
            pet->overfeed_count = 1;
        } else if (pet->overfeed_count < 10) {
            /* Keep the counter inside the range accepted by companion_pet_valid(). */
            pet->overfeed_count++;
        }
        if (pet->health > 10) pet->health -= 10;
        if (pet->mood > 5) pet->mood -= 5;
        if (pet->overfeed_count >= 2) make_sick(pet, COMPANION_PET_SICK_OVERFEED);
        return COMPANION_PET_ACTION_OVERFED;
    }

    bool on_time_meal = pet->satiety >= 30 && pet->satiety <= 45;
    uint32_t xp_gain = in_break ? 8u : 5u;
    int mood_gain = 1 + (on_time_meal ? 5 : 0) + (in_break ? 4 : 0);
    if (pet->personality == COMPANION_PET_PERSONALITY_FOODIE) mood_gain *= 2;
    pet->xp = clamp_xp(pet->xp + xp_gain);
    pet->satiety = clamp_u8((int)pet->satiety + COMPANION_PET_FEED_SATIETY);
    pet->mood = clamp_u8((int)pet->mood + mood_gain);
    add_bond(pet, on_time_meal ? 5u : 3u, reunion);
    pet->hungry_since_epoch = 0;
    update_stage(pet);
    return COMPANION_PET_ACTION_OK;
}

companion_pet_action_result_t companion_pet_feed(companion_pet_t *pet, bool time_valid,
                                                  int64_t now_epoch)
{
    return companion_pet_feed_ex(pet, time_valid, now_epoch, false);
}

companion_pet_action_result_t companion_pet_medicine(companion_pet_t *pet, bool time_valid,
                                                      int64_t now_epoch)
{
    if (!pet) return COMPANION_PET_ACTION_NO_MEDICINE;
    if (!action_time_ready(pet, time_valid, now_epoch))
        return COMPANION_PET_ACTION_NO_TIME;
    if (!pet->sick) return COMPANION_PET_ACTION_NOT_SICK;
    if (pet->medicine == 0) return COMPANION_PET_ACTION_NO_MEDICINE;
    if (cooldown_active(pet->last_medicine_epoch, now_epoch,
                        COMPANION_PET_MEDICINE_COOLDOWN_SECONDS))
        return COMPANION_PET_ACTION_COOLDOWN;

    bool reunion = is_reunion(pet, time_valid, now_epoch);
    pet->medicine--;
    pet->last_medicine_epoch = now_epoch;
    pet->last_interaction_epoch = now_epoch;
    pet->health = clamp_u8((int)pet->health + 45);
    pet->sick = false;
    pet->sick_reason = COMPANION_PET_SICK_NONE;
    pet->sleep_recovery_seconds = 0;
    /*
     * Medicine does not erase the underlying hunger/dirt condition, but it
     * must restart the sickness clock. Keeping an expired timestamp would
     * make the next tick re-sicken the pet one second after treatment.
     */
    pet->hungry_since_epoch = pet->satiety == 0 ? now_epoch : 0;
    pet->dirty_since_epoch = pet->hygiene < 20 ? now_epoch : 0;
    pet->mood = clamp_u8((int)pet->mood + 5);
    add_bond(pet, 8u, reunion);
    pet->xp = clamp_xp(pet->xp + 10u);
    update_stage(pet);
    return COMPANION_PET_ACTION_OK;
}

companion_pet_action_result_t companion_pet_play_ex(companion_pet_t *pet, bool time_valid,
                                                    int64_t now_epoch, bool in_break)
{
    if (!pet) return COMPANION_PET_ACTION_TOO_SICK;
    if (!action_time_ready(pet, time_valid, now_epoch))
        return COMPANION_PET_ACTION_NO_TIME;
    if (pet->sick) return COMPANION_PET_ACTION_TOO_SICK;
    uint32_t cd = pet->personality == COMPANION_PET_PERSONALITY_CUDDLY
                      ? (COMPANION_PET_PLAY_COOLDOWN_SECONDS * 3u / 4u)
                      : COMPANION_PET_PLAY_COOLDOWN_SECONDS;
    if (cooldown_active(pet->last_played_epoch, now_epoch, cd))
        return COMPANION_PET_ACTION_COOLDOWN;
    bool reunion = is_reunion(pet, time_valid, now_epoch);
    pet->last_played_epoch = now_epoch;
    pet->last_interaction_epoch = now_epoch;
    if (pet->care_count < UINT16_MAX) pet->care_count++;
    int mood_gain = (in_break ? 22 : 15) +
                    (pet->personality == COMPANION_PET_PERSONALITY_CUDDLY ? 5 : 0);
    pet->mood = clamp_u8((int)pet->mood + mood_gain);
    if (!in_break && pet->satiety > 2) pet->satiety -= 2;
    uint32_t xp_gain = in_break ? 12u : 8u;
    if (pet->daily_quirk == COMPANION_PET_QUIRK_PLAYFUL_DAY) xp_gain *= 2u;
    pet->xp = clamp_xp(pet->xp + xp_gain);
    add_bond(pet, in_break ? 10u : 6u, reunion);
    update_stage(pet);
    return COMPANION_PET_ACTION_OK;
}

companion_pet_action_result_t companion_pet_play(companion_pet_t *pet, bool time_valid,
                                                 int64_t now_epoch)
{
    return companion_pet_play_ex(pet, time_valid, now_epoch, false);
}

companion_pet_action_result_t companion_pet_clean(companion_pet_t *pet, bool time_valid,
                                                  int64_t now_epoch)
{
    if (!pet) return COMPANION_PET_ACTION_COOLDOWN;
    if (!action_time_ready(pet, time_valid, now_epoch))
        return COMPANION_PET_ACTION_NO_TIME;
    uint32_t cd = pet->personality == COMPANION_PET_PERSONALITY_CUDDLY
                      ? (COMPANION_PET_CLEAN_COOLDOWN_SECONDS * 3u / 4u)
                      : COMPANION_PET_CLEAN_COOLDOWN_SECONDS;
    if (cooldown_active(pet->last_cleaned_epoch, now_epoch, cd))
        return COMPANION_PET_ACTION_COOLDOWN;
    bool reunion = is_reunion(pet, time_valid, now_epoch);
    pet->last_cleaned_epoch = now_epoch;
    pet->last_interaction_epoch = now_epoch;
    if (pet->care_count < UINT16_MAX) pet->care_count++;
    pet->hygiene = clamp_u8((int)pet->hygiene + 50);
    pet->dirty_since_epoch = 0;
    pet->mood = clamp_u8((int)pet->mood + 3);
    /* A successful clean always cures dirt sickness, even from hygiene 0. */
    bool cured = false;
    if (pet->sick && pet->sick_reason == COMPANION_PET_SICK_DIRT) {
        pet->sick = false;
        pet->sick_reason = COMPANION_PET_SICK_NONE;
        cured = true;
    }
    add_bond(pet, cured ? 8u : 4u, reunion);
    pet->xp = clamp_xp(pet->xp + 5u);
    update_stage(pet);
    return COMPANION_PET_ACTION_OK;
}

bool companion_pet_is_energetic(const companion_pet_t *pet)
{
    if (!pet) return false;
    return !pet->sick && pet->satiety >= 50 && pet->mood >= 70 && pet->hygiene >= 40;
}

bool companion_pet_is_golden(const companion_pet_t *pet)
{
    if (!pet) return false;
    return pet->stage == COMPANION_PET_STAGE_ADULT &&
           pet->xp >= 1500u && pet->bond >= COMPANION_PET_BOND_MAX;
}

/*
 * Per-stage base threshold for the proximity ("come to the window") need.
 *
 * GROWTH_COMPLEXITY_PLAN.md 3.3 proposes a differentiated table
 * (BABY 1.5h / CHILD 2.5h / TEEN 4.0h / ADULT 4.5h / GOLDEN 6.0h), but those are
 * unapproved product numbers and the whole table is meant to replace the single
 * BALANCE_SHEET 7 row in one governed edit. Until that approval lands, every
 * stage keeps today's shipped 3.5h, so turning on the bond multiplier changes
 * nothing for a fresh pet (bond 0 -> x1.00) and is trivially reversible.
 */
static uint32_t stage_base_threshold_seconds(const companion_pet_t *pet)
{
    (void)pet;
    return COMPANION_PET_LONELY_SECONDS;
}

uint32_t companion_pet_proximity_threshold_seconds(const companion_pet_t *pet)
{
    if (!pet) return COMPANION_PET_LONELY_SECONDS;
    uint64_t threshold = (uint64_t)stage_base_threshold_seconds(pet);
    uint64_t bond = pet->bond > COMPANION_PET_BOND_MAX ? COMPANION_PET_BOND_MAX : pet->bond;
    /* scale = BOND_MAX * 100 + bond * K, so K is a whole percentage. */
    uint64_t scale = (uint64_t)COMPANION_PET_BOND_MAX * 100u +
                     bond * (uint64_t)COMPANION_PET_BOND_THRESHOLD_K;
    threshold = (threshold * scale) / ((uint64_t)COMPANION_PET_BOND_MAX * 100u);
    if (threshold > COMPANION_PET_EPOCH_MAX) threshold = COMPANION_PET_EPOCH_MAX;
    return (uint32_t)threshold;
}

uint8_t companion_pet_approach_salience(const companion_pet_t *pet, bool time_valid,
                                        int64_t now_epoch)
{
    if (!pet || !time_valid || pet->last_interaction_epoch <= 0) return 0;
    if (now_epoch <= pet->last_interaction_epoch) return 0;
    uint64_t elapsed = (uint64_t)(now_epoch - pet->last_interaction_epoch);
    uint64_t threshold = companion_pet_proximity_threshold_seconds(pet);
    if (threshold == 0) return 100;
    if (elapsed >= threshold) return 100;
    return (uint8_t)((elapsed * 100u) / threshold);
}

bool companion_pet_is_lonely(const companion_pet_t *pet, bool time_valid, int64_t now_epoch)
{
    if (!pet || !time_valid || pet->last_interaction_epoch <= 0) return false;
    /* GOLDEN is past "seeking attention": it waits quietly, never lonely. */
    if (companion_pet_is_golden(pet)) return false;
    if (now_epoch <= pet->last_interaction_epoch) return false;
    /* Bond raises the threshold: tolerance for absence grows with the relationship. */
    return (uint64_t)(now_epoch - pet->last_interaction_epoch) >=
           companion_pet_proximity_threshold_seconds(pet);
}

void companion_pet_note_interaction(companion_pet_t *pet, bool time_valid, int64_t now_epoch)
{
    if (!pet || !time_valid || !companion_time_plausible(now_epoch) ||
        now_epoch > COMPANION_PET_EPOCH_MAX)
        return;
    pet->last_interaction_epoch = now_epoch;
}

void companion_pet_note_night_focus(companion_pet_t *pet)
{
    if (!pet) return;
    if (pet->night_focus_count < UINT16_MAX) pet->night_focus_count++;
    if (pet->night_focus_tonight < 255u) pet->night_focus_tonight++;
    if (pet->night_focus_tonight >= 2u &&
        pet->personality != COMPANION_PET_PERSONALITY_NIGHT_OWL) {
        make_sick(pet, COMPANION_PET_SICK_FATIGUE);
    }
}

void companion_pet_on_goal_met(companion_pet_t *pet)
{
    if (!pet) return;
    if (pet->food < COMPANION_PET_FOOD_MAX) pet->food++;
    pet->xp = clamp_xp(pet->xp + 15u);
    add_bond(pet, 5u, false);
    update_stage(pet);
}

bool companion_pet_on_focus_completed_ex(companion_pet_t *pet, bool *bonus_food_out)
{
    if (bonus_food_out) *bonus_food_out = false;
    if (!pet) return false;
    bool energetic = companion_pet_is_energetic(pet);
    if (pet->focus_count < COMPANION_PET_XP_MAX) pet->focus_count++;
    if (pet->food < COMPANION_PET_FOOD_MAX) pet->food++;
    if (energetic && pet->focus_count % 2u == 0 && pet->food < COMPANION_PET_FOOD_MAX) {
        pet->food++;
        if (bonus_food_out) *bonus_food_out = true;
    }
    if (pet->focus_count % 4u == 0 && pet->medicine < COMPANION_PET_MEDICINE_MAX)
        pet->medicine++;
    uint32_t xp_gain = energetic ? 25u : 20u;
    if (pet->personality == COMPANION_PET_PERSONALITY_SCHOLAR) xp_gain += 5u;
    if (pet->daily_quirk == COMPANION_PET_QUIRK_STUDY_SPARK) xp_gain += 5u;
    pet->xp = clamp_xp(pet->xp + xp_gain);
    add_bond(pet, energetic ? 6u : 4u, false);
    update_stage(pet);
    return energetic;
}

void companion_pet_on_focus_completed(companion_pet_t *pet)
{
    companion_pet_on_focus_completed_ex(pet, NULL);
}

bool companion_pet_focus_warmth(companion_pet_t *pet)
{
    if (!pet || pet->satiety >= 30) return false;
    pet->satiety = clamp_u8((int)pet->satiety + COMPANION_PET_FOCUS_WARMTH);
    pet->hungry_since_epoch = 0;
    return true;
}

companion_vitality_t companion_pet_vitality(const companion_pet_t *pet)
{
    if (!pet) return COMPANION_VITALITY_HUNGRY;
    if (pet->sick) return COMPANION_VITALITY_SICK;
    if (pet->satiety < 30) return COMPANION_VITALITY_HUNGRY;
    return COMPANION_VITALITY_FULL;
}

const char *companion_pet_stage_name(companion_pet_stage_t stage)
{
    switch (stage) {
    case COMPANION_PET_STAGE_BABY: return "baby";
    case COMPANION_PET_STAGE_CHILD: return "child";
    case COMPANION_PET_STAGE_TEEN: return "teen";
    case COMPANION_PET_STAGE_ADULT: return "adult";
    default: return "baby";
    }
}

const char *companion_pet_stage_short_name(companion_pet_stage_t stage)
{
    switch (stage) {
    case COMPANION_PET_STAGE_BABY: return "BABY";
    case COMPANION_PET_STAGE_CHILD: return "CHILD";
    case COMPANION_PET_STAGE_TEEN: return "TEEN";
    case COMPANION_PET_STAGE_ADULT: return "ADULT";
    default: return "BABY";
    }
}

const char *companion_pet_sick_reason_name(companion_pet_sick_reason_t reason)
{
    switch (reason) {
    case COMPANION_PET_SICK_STARVATION: return "starvation";
    case COMPANION_PET_SICK_OVERFEED: return "overfeed";
    case COMPANION_PET_SICK_DIRT: return "dirt";
    case COMPANION_PET_SICK_FATIGUE: return "fatigue";
    default: return "none";
    }
}

const char *companion_pet_personality_name(companion_pet_personality_t personality)
{
    switch (personality) {
    case COMPANION_PET_PERSONALITY_SCHOLAR: return "scholar";
    case COMPANION_PET_PERSONALITY_FOODIE: return "foodie";
    case COMPANION_PET_PERSONALITY_CUDDLY: return "cuddly";
    case COMPANION_PET_PERSONALITY_NIGHT_OWL: return "night_owl";
    default: return "growing";
    }
}

const char *companion_pet_quirk_name(companion_pet_quirk_t quirk)
{
    switch (quirk) {
    case COMPANION_PET_QUIRK_LUCKY_SNACK: return "lucky_snack";
    case COMPANION_PET_QUIRK_PLAYFUL_DAY: return "playful_day";
    case COMPANION_PET_QUIRK_COZY_DAY: return "cozy_day";
    case COMPANION_PET_QUIRK_STUDY_SPARK: return "study_spark";
    default: return "none";
    }
}

const char *companion_pet_action_result_name(companion_pet_action_result_t result)
{
    switch (result) {
    case COMPANION_PET_ACTION_OK: return "ok";
    case COMPANION_PET_ACTION_COOLDOWN: return "cooldown";
    case COMPANION_PET_ACTION_NO_FOOD: return "no_food";
    case COMPANION_PET_ACTION_NO_MEDICINE: return "no_medicine";
    case COMPANION_PET_ACTION_NOT_SICK: return "not_sick";
    case COMPANION_PET_ACTION_TOO_SICK: return "too_sick";
    case COMPANION_PET_ACTION_OVERFED: return "overfed";
    case COMPANION_PET_ACTION_NO_TIME: return "no_time";
    default: return "invalid";
    }
}
