#include <assert.h>
#include <stdio.h>

#include "companion_pet.h"
#include "companion_ui.h"

static void expect_sprite(const char *label, deskpal_sprite_id_t got, deskpal_sprite_id_t want)
{
    if (got == want) return;
    fprintf(stderr, "%s: got sprite %d, want %d\n", label, (int)got, (int)want);
    assert(got == want);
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
    puts("companion feed sprite tests passed");
    return 0;
}
