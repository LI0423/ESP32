#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "companion_model.h"
#include "companion_pet.h"
#include "companion_ui.h"

extern const uint8_t *lcd_stub_last_scaled_sprite;
extern int lcd_stub_last_scaled_scale;

static void expect_sprite(const char *label, deskpal_sprite_id_t got, deskpal_sprite_id_t want)
{
    if (got == want) return;
    fprintf(stderr, "%s: got sprite %d, want %d\n", label, (int)got, (int)want);
    assert(got == want);
}

static void render_focus_stage(companion_pet_stage_t stage)
{
    companion_state_t state;
    memset(&state, 0, sizeof(state));
    state.phase = COMPANION_PHASE_FOCUS;
    state.remaining_seconds = 1500;
    state.total_seconds = 1500;
    state.daily_goal = 4;
    state.vitality = COMPANION_VITALITY_FULL;
    state.pet.stage = stage;
    state.pet.age_days = 3;
    state.pet.xp = 100;
    state.pet.bond = 100;
    state.pet.satiety = 80;
    state.pet.health = 80;
    state.pet.mood = 80;
    state.pet.hygiene = 80;
    state.accessory = 1; /* COMPANION_ACC_NONE */
    strcpy(state.clock, "12:00");
    for (int i = 0; i < 4; i++) {
        lcd_stub_last_scaled_sprite = NULL;
        lcd_stub_last_scaled_scale = 0;
        companion_ui_render(&state);
    }
}

static void test_focus_uses_current_growth_stage_body(void)
{
    /* Focus must show the same grown body as companion mode, not a generic
     * squint frame. tick10 is 0 in the host stub, so the blink frame wins. */
    struct {
        const char *label;
        companion_pet_stage_t stage;
        deskpal_sprite_id_t want;
        deskpal_sprite_id_t want_blink;
    } cases[] = {
        {"child focus body", COMPANION_PET_STAGE_CHILD, DESKPAL_SPRITE_CHILD, DESKPAL_SPRITE_CHILD_BLINK},
        {"teen focus body",  COMPANION_PET_STAGE_TEEN,  DESKPAL_SPRITE_TEEN,  DESKPAL_SPRITE_TEEN_BLINK},
        {"adult focus body", COMPANION_PET_STAGE_ADULT, DESKPAL_SPRITE_ADULT, DESKPAL_SPRITE_ADULT_BLINK},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        render_focus_stage(cases[i].stage);
        const uint8_t *want = deskpal_sprite_data(cases[i].want);
        const uint8_t *want_blink = deskpal_sprite_data(cases[i].want_blink);
        if (lcd_stub_last_scaled_sprite != want &&
            lcd_stub_last_scaled_sprite != want_blink) {
            fprintf(stderr, "%s: got %p, want %p or %p\n", cases[i].label,
                    (const void *)lcd_stub_last_scaled_sprite,
                    (const void *)want, (const void *)want_blink);
            assert(0);
        }
        assert(lcd_stub_last_scaled_scale == 100);
    }
}

static void test_successful_feed_uses_two_yearring_frames(void)
{
    /* 2-frame care loop: ~(tick/3) even is frame 1, odd is frame 2. */
    expect_sprite("adult feed frame 1",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_ADULT,
                                                        COMPANION_PET_ACTION_FEED, 0),
                  DESKPAL_SPRITE_ACTION_FEED);
    expect_sprite("adult feed frame 2",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_ADULT,
                                                        COMPANION_PET_ACTION_FEED, 3),
                  DESKPAL_SPRITE_ACTION_FEED_2);
    expect_sprite("adult feed frame 1 again",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_ADULT,
                                                        COMPANION_PET_ACTION_FEED, 6),
                  DESKPAL_SPRITE_ACTION_FEED);
    expect_sprite("adult feed frame 2 again",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_ADULT,
                                                        COMPANION_PET_ACTION_FEED, 9),
                  DESKPAL_SPRITE_ACTION_FEED_2);

    expect_sprite("child feed frame 1",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_CHILD,
                                                        COMPANION_PET_ACTION_FEED, 0),
                  DESKPAL_SPRITE_CHILD_ACTION_FEED);
    expect_sprite("child feed frame 2",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_CHILD,
                                                        COMPANION_PET_ACTION_FEED, 3),
                  DESKPAL_SPRITE_CHILD_ACTION_FEED_2);
    expect_sprite("teen feed frame 1",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_TEEN,
                                                        COMPANION_PET_ACTION_FEED, 0),
                  DESKPAL_SPRITE_TEEN_ACTION_FEED);
    expect_sprite("teen feed frame 2",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_TEEN,
                                                        COMPANION_PET_ACTION_FEED, 3),
                  DESKPAL_SPRITE_TEEN_ACTION_FEED_2);

    expect_sprite("adult medicine still year-ring",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_ADULT,
                                                        COMPANION_PET_ACTION_MEDICINE, 0),
                  DESKPAL_SPRITE_ACTION_MEDICINE);
    expect_sprite("adult play frame 2",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_ADULT,
                                                        COMPANION_PET_ACTION_PLAY, 3),
                  DESKPAL_SPRITE_ACTION_PLAY_2);
    expect_sprite("child clean frame 2",
                  companion_ui_successful_action_sprite(COMPANION_PET_STAGE_CHILD,
                                                        COMPANION_PET_ACTION_CLEAN, 3),
                  DESKPAL_SPRITE_CHILD_ACTION_CLEAN_2);
}

int main(void)
{
    test_successful_feed_uses_two_yearring_frames();
    test_focus_uses_current_growth_stage_body();
    puts("companion feed sprite tests passed");
    return 0;
}
