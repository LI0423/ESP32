/*
 * 30-day director cadence simulation (host-only, no hardware).
 *
 * The on-device acceptance pass proves an event *renders*; this proves the
 * schedule has the shape the design asks for. GROWTH_COMPLEXITY_PLAN L7 warns
 * that designers want the player to see every event every time and must resist
 * it, so the question this answers is: over a month, how often does something
 * actually happen, and does the calm/stirring cycle hold?
 *
 * Usage: director_sim [days] [seed]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "companion_director.h"
#include "companion_model.h"
#include "companion_pet.h"

#define HOURS_PER_DAY 24
#define DAY_MS (24u * 3600u * 1000u)

static const char *const k_weather[] = {"clear", "cloudy", "rain", "snow"};

static companion_state_t base_state(int day_index)
{
    companion_state_t s;
    memset(&s, 0, sizeof(s));
    s.phase = COMPANION_PHASE_COMPANION;
    s.time_valid = true;
    s.pet.stage = COMPANION_PET_STAGE_ADULT; /* budget 50 */
    s.pet.age_days = 30 + (uint32_t)day_index;
    s.pet.xp = 900;
    s.pet.bond = 600;
    s.pet.satiety = 80;
    s.pet.health = 100;
    s.pet.mood = 80;
    s.pet.hygiene = 100;
    s.pet.food = 5;
    s.day_key = 20261201 + day_index;
    return s;
}

int main(int argc, char **argv)
{
    int days = argc > 1 ? atoi(argv[1]) : 30;
    uint32_t seed = argc > 2 ? (uint32_t)strtoul(argv[2], NULL, 10) : 20261201u;
    if (days <= 0 || days > 400) days = 30;

    companion_director_t d;
    companion_director_init(&d, seed);
    d.enabled = true;

    int counts[COMPANION_EVENT_COUNT];
    memset(counts, 0, sizeof(counts));
    int total_events = 0;
    int phase_days[3] = {0, 0, 0};

    printf("day   date      weather  phase      event\n");
    printf("----  --------  -------  ---------  -------------------\n");

    uint32_t rng = seed | 1u;
    for (int day = 0; day < days; day++) {
        companion_state_t s = base_state(day);
        /* Deterministic weather so runs are reproducible. */
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        s.weather = (companion_weather_t)(rng % 4u);

        const char *fired_name = "-";
        uint8_t phase_seen = 0;
        for (int hour = 0; hour < HOURS_PER_DAY; hour++) {
            snprintf(s.clock, sizeof(s.clock), "%02d:30", hour);
            uint32_t now_ms = (uint32_t)day * DAY_MS + (uint32_t)hour * 3600000u;
            companion_director_event_t e = companion_director_tick(&d, &s, now_ms);
            if (hour == 0) phase_seen = d.phase;
            if (e != COMPANION_EVENT_NONE) {
                fired_name = companion_director_event_name(e);
                counts[e]++;
                total_events++;
            }
        }
        if (phase_seen < 3) phase_days[phase_seen]++;

        printf("%3d   2026%04d  %-7s  %-9s  %s\n", day + 1,
               1201 + day, k_weather[s.weather],
               companion_director_phase_name(phase_seen), fired_name);
    }

    printf("\n--- %d days, %d events (%.1f%% of days) ---\n",
           days, total_events, 100.0 * (double)total_events / (double)days);

    printf("phase days: calm=%d stirring=%d after=%d\n",
           phase_days[0], phase_days[1], phase_days[2]);

    printf("\nevent distribution:\n");
    for (uint8_t e = COMPANION_EVENT_BUTTERFLY; e < COMPANION_EVENT_COUNT; e++) {
        int pct = total_events ? (counts[e] * 100) / total_events : 0;
        printf("  %-12s %3d  (%2d%%)\n", companion_director_event_name(e),
               counts[e], pct);
    }
    return 0;
}
