#pragma once

#include <stdint.h>

enum {
    DESKPAL_CHAR_W = 128,
    DESKPAL_CHAR_H = 128,
    DESKPAL_CHAR_X = 56,
    DESKPAL_CHAR_Y = 43,
    DESKPAL_STAGE_CX = 120,
    DESKPAL_STAGE_CY = 20,
    /* "ND" left edge. cy matches the stage label. "999D" occupies x 10..42, y 16..24. */
    DESKPAL_STREAK_X = 10,
    DESKPAL_STREAK_CY = 20,
    DESKPAL_TIME_CX = 120,
    DESKPAL_TIME_CY = 198,
    DESKPAL_TODAY_CX = 120,
    DESKPAL_TODAY_CY = 219,
    DESKPAL_DOT_CX = 222,
    DESKPAL_DOT_CY = 18,
    DESKPAL_DOT_R = 5,
    /* Status badges sit snug beside the pet's top-left ear. */
    DESKPAL_PILL_SIZE = 32,
    DESKPAL_PILL_X = DESKPAL_CHAR_X - 2,
    DESKPAL_PILL_Y = DESKPAL_CHAR_Y + 2,
    DESKPAL_PILL_BLINK_MS = 500,
    DESKPAL_HUNGER_SIZE = DESKPAL_PILL_SIZE,
    DESKPAL_HUNGER_X = DESKPAL_PILL_X,
    DESKPAL_HUNGER_Y = DESKPAL_PILL_Y,
    DESKPAL_SLEEP_SIZE = DESKPAL_PILL_SIZE,
    DESKPAL_SLEEP_X = DESKPAL_PILL_X,
    DESKPAL_SLEEP_Y = DESKPAL_PILL_Y,
    DESKPAL_OVERFEED_SIZE = DESKPAL_PILL_SIZE,
    DESKPAL_OVERFEED_X = DESKPAL_PILL_X,
    DESKPAL_OVERFEED_Y = DESKPAL_PILL_Y,
    DESKPAL_DIRTY_SIZE = DESKPAL_PILL_SIZE,
    DESKPAL_DIRTY_X = DESKPAL_PILL_X,
    DESKPAL_DIRTY_Y = DESKPAL_PILL_Y,
    DESKPAL_LONELY_SIZE = DESKPAL_PILL_SIZE,
    DESKPAL_LONELY_X = DESKPAL_PILL_X,
    DESKPAL_LONELY_Y = DESKPAL_PILL_Y,
    DESKPAL_PALETTE_LEN = 32,
    DESKPAL_STORY_PALETTE_LEN = 64,
    DESKPAL_YEARRING_PALETTE_LEN = 64,
    DESKPAL_PAL_GROUP_TIMER = 0,
    DESKPAL_PAL_GROUP_VITALITY = 1,
    DESKPAL_PAL_GROUP_STORY = 2,
    DESKPAL_PAL_GROUP_YEARRING = 3,
    DESKPAL_BG_W = 240,
    DESKPAL_BG_H = 240,
    DESKPAL_TRANSPARENT_INDEX = 0,
};

/* RGB565 */
enum {
    DESKPAL_BG_FOCUS = 0x4942,
    DESKPAL_BG_BREAK = 0x438B,
    DESKPAL_BG_COMPLETE = 0xE505,
    DESKPAL_BG_STANDBY = 0x08A5,
    DESKPAL_DOT_ONLINE = 0x2EAD,
};

typedef enum {
    DESKPAL_SPRITE_FOCUS = 0,
    DESKPAL_SPRITE_BREAK,
    DESKPAL_SPRITE_COMPLETE,
    DESKPAL_SPRITE_STANDBY,
    DESKPAL_SPRITE_HUNGRY,
    DESKPAL_SPRITE_SICK,
    DESKPAL_SPRITE_BABY,
    DESKPAL_SPRITE_CHILD,
    DESKPAL_SPRITE_TEEN,
    DESKPAL_SPRITE_ADULT,
    DESKPAL_SPRITE_ACTION_FEED,
    DESKPAL_SPRITE_ACTION_MEDICINE,
    DESKPAL_SPRITE_ACTION_PLAY,
    DESKPAL_SPRITE_ACTION_CLEAN,
    DESKPAL_SPRITE_SLEEP,
    DESKPAL_SPRITE_DIRTY,
    DESKPAL_SPRITE_OVERFED,
    DESKPAL_SPRITE_BORED,
    DESKPAL_SPRITE_ENERGETIC,
    DESKPAL_SPRITE_BABY_BLINK,
    DESKPAL_SPRITE_CHILD_BLINK,
    DESKPAL_SPRITE_TEEN_BLINK,
    DESKPAL_SPRITE_ADULT_BLINK,
    DESKPAL_SPRITE_SLEEP_2,
    DESKPAL_SPRITE_ACTION_FEED_2,
    DESKPAL_SPRITE_ACTION_PLAY_2,
    DESKPAL_SPRITE_ACTION_CLEAN_2,
    DESKPAL_SPRITE_FOCUS_BLINK,
    DESKPAL_SPRITE_ACTION_MEDICINE_2,
    DESKPAL_SPRITE_HUNGRY_2,
    DESKPAL_SPRITE_SICK_2,
    DESKPAL_SPRITE_BORED_2,
    DESKPAL_SPRITE_ENERGETIC_2,
    DESKPAL_SPRITE_WALK_LEFT,
    DESKPAL_SPRITE_WALK_RIGHT,
    DESKPAL_SPRITE_YAWN,
    DESKPAL_SPRITE_PEEK,
    DESKPAL_SPRITE_ACC_GLASSES,
    DESKPAL_SPRITE_ACC_CHEF,
    DESKPAL_SPRITE_ACC_NIGHTCAP,
    DESKPAL_SPRITE_ACC_BOW,
    DESKPAL_SPRITE_ACC_CROWN,
    DESKPAL_SPRITE_ACC_SHADES,
    DESKPAL_SPRITE_DIRTY_2,
    DESKPAL_SPRITE_OVERFED_2,
    DESKPAL_SPRITE_BABY_CURIOUS,
    DESKPAL_SPRITE_BABY_HAPPY2,
    DESKPAL_SPRITE_GAZE,
    DESKPAL_SPRITE_ACC_UMBRELLA,
    DESKPAL_SPRITE_CHILD_FOCUS,
    DESKPAL_SPRITE_CHILD_FOCUS_BLINK,
    DESKPAL_SPRITE_CHILD_HUNGRY,
    DESKPAL_SPRITE_CHILD_HUNGRY_2,
    DESKPAL_SPRITE_CHILD_SICK,
    DESKPAL_SPRITE_CHILD_SICK_2,
    DESKPAL_SPRITE_CHILD_GAZE,
    DESKPAL_SPRITE_CHILD_WALK_LEFT,
    DESKPAL_SPRITE_CHILD_WALK_RIGHT,
    DESKPAL_SPRITE_CHILD_YAWN,
    DESKPAL_SPRITE_CHILD_PEEK,
    DESKPAL_SPRITE_CHILD_ENERGETIC,
    DESKPAL_SPRITE_CHILD_ENERGETIC_2,
    DESKPAL_SPRITE_CHILD_SLEEP_FACE,
    DESKPAL_SPRITE_CHILD_SLEEP_FACE_2,
    DESKPAL_SPRITE_CHILD_BORED,
    DESKPAL_SPRITE_CHILD_BORED_2,
    DESKPAL_SPRITE_CHILD_DIRTY,
    DESKPAL_SPRITE_CHILD_DIRTY_2,
    DESKPAL_SPRITE_CHILD_OVERFED,
    DESKPAL_SPRITE_CHILD_OVERFED_2,
    DESKPAL_SPRITE_CHILD_ACTION_FEED,
    DESKPAL_SPRITE_CHILD_ACTION_FEED_2,
    DESKPAL_SPRITE_CHILD_ACTION_MEDICINE,
    DESKPAL_SPRITE_CHILD_ACTION_MEDICINE_2,
    DESKPAL_SPRITE_CHILD_ACTION_PLAY,
    DESKPAL_SPRITE_CHILD_ACTION_PLAY_2,
    DESKPAL_SPRITE_CHILD_ACTION_CLEAN,
    DESKPAL_SPRITE_CHILD_ACTION_CLEAN_2,
    DESKPAL_SPRITE_TEEN_FOCUS,
    DESKPAL_SPRITE_TEEN_FOCUS_BLINK,
    DESKPAL_SPRITE_TEEN_HUNGRY,
    DESKPAL_SPRITE_TEEN_HUNGRY_2,
    DESKPAL_SPRITE_TEEN_SICK,
    DESKPAL_SPRITE_TEEN_SICK_2,
    DESKPAL_SPRITE_TEEN_GAZE,
    DESKPAL_SPRITE_TEEN_WALK_LEFT,
    DESKPAL_SPRITE_TEEN_WALK_RIGHT,
    DESKPAL_SPRITE_TEEN_YAWN,
    DESKPAL_SPRITE_TEEN_PEEK,
    DESKPAL_SPRITE_TEEN_ENERGETIC,
    DESKPAL_SPRITE_TEEN_ENERGETIC_2,
    DESKPAL_SPRITE_TEEN_SLEEP_FACE,
    DESKPAL_SPRITE_TEEN_SLEEP_FACE_2,
    DESKPAL_SPRITE_TEEN_BORED,
    DESKPAL_SPRITE_TEEN_BORED_2,
    DESKPAL_SPRITE_TEEN_DIRTY,
    DESKPAL_SPRITE_TEEN_DIRTY_2,
    DESKPAL_SPRITE_TEEN_OVERFED,
    DESKPAL_SPRITE_TEEN_OVERFED_2,
    DESKPAL_SPRITE_TEEN_ACTION_FEED,
    DESKPAL_SPRITE_TEEN_ACTION_FEED_2,
    DESKPAL_SPRITE_TEEN_ACTION_MEDICINE,
    DESKPAL_SPRITE_TEEN_ACTION_MEDICINE_2,
    DESKPAL_SPRITE_TEEN_ACTION_PLAY,
    DESKPAL_SPRITE_TEEN_ACTION_PLAY_2,
    DESKPAL_SPRITE_TEEN_ACTION_CLEAN,
    DESKPAL_SPRITE_TEEN_ACTION_CLEAN_2,
    DESKPAL_SPRITE_EAT_0,
    DESKPAL_SPRITE_EAT_1,
    DESKPAL_SPRITE_EAT_2,
    DESKPAL_SPRITE_EAT_3,
    DESKPAL_SPRITE_COUNT
} deskpal_sprite_id_t;

typedef enum {
    DESKPAL_BADGE_SICK_PILL = 0,
    DESKPAL_BADGE_HUNGRY_RICE,
    DESKPAL_BADGE_SLEEP_ZZZ,
    DESKPAL_BADGE_OVERFEED_WARN,
    DESKPAL_BADGE_DIRTY_SOAP,
    DESKPAL_BADGE_LONELY_HEART,
    DESKPAL_BADGE_SILL_BOWL,
    DESKPAL_BADGE_SILL_BALL,
    DESKPAL_BADGE_SILL_CANDY,
    DESKPAL_BADGE_PROP_BOOKS,
    DESKPAL_BADGE_PROP_TEACUP,
    DESKPAL_BADGE_PROP_DAISY,
    DESKPAL_BADGE_PROP_LANTERN,
    DESKPAL_BADGE_COUNT
} deskpal_badge_id_t;

typedef enum {
    DESKPAL_BG_ID_BABY = 0,
    DESKPAL_BG_ID_CHILD,
    DESKPAL_BG_ID_TEEN,
    DESKPAL_BG_ID_ADULT,
    DESKPAL_BG_ID_COUNT
} deskpal_bg_id_t;

#ifdef __cplusplus
extern "C" {
#endif

extern const uint16_t deskpal_palette[DESKPAL_PALETTE_LEN];
/* Hungry/sick share their own 32-color palette so the warm timer-face colors
 * above stay byte-identical. Index 0 is transparent in both palettes. */
extern const uint16_t deskpal_vitality_palette[DESKPAL_PALETTE_LEN];
extern const uint16_t deskpal_story_palette[DESKPAL_STORY_PALETTE_LEN];
extern const uint16_t deskpal_yearring_palette[DESKPAL_YEARRING_PALETTE_LEN];
extern const uint8_t deskpal_sprite_focus[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_break[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_complete[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_standby[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_hungry[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_sick[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_baby[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_child[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_teen[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_adult[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sick_pill[DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE];
extern const uint8_t deskpal_hungry_rice[DESKPAL_HUNGER_SIZE * DESKPAL_HUNGER_SIZE];
extern const uint8_t deskpal_sleep_zzz[DESKPAL_SLEEP_SIZE * DESKPAL_SLEEP_SIZE];
extern const uint8_t deskpal_overfeed_warn[DESKPAL_OVERFEED_SIZE * DESKPAL_OVERFEED_SIZE];
extern const uint8_t deskpal_dirty_soap[DESKPAL_DIRTY_SIZE * DESKPAL_DIRTY_SIZE];
extern const uint8_t deskpal_lonely_heart[DESKPAL_LONELY_SIZE * DESKPAL_LONELY_SIZE];
extern const uint8_t deskpal_sprite_action_feed[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_action_medicine[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_action_play[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_action_clean[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_sleep[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_dirty[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_overfed[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_bored[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_energetic[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_baby_blink[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_child_blink[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_teen_blink[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_adult_blink[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_sleep_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_action_feed_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_action_play_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_action_clean_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_focus_blink[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_action_medicine_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_hungry_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_sick_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_bored_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_energetic_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_walk_left[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_walk_right[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_yawn[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_peek[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_acc_glasses[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_acc_chef[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_acc_nightcap[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_acc_bow[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_acc_crown[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_acc_shades[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_dirty_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_overfed_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_baby_curious[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_baby_happy2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_gaze[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_acc_umbrella[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sill_bowl[DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE];
extern const uint8_t deskpal_sill_ball[DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE];
extern const uint8_t deskpal_sill_candy[DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE];
extern const uint8_t deskpal_prop_books[DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE];
extern const uint8_t deskpal_prop_teacup[DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE];
extern const uint8_t deskpal_prop_daisy[DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE];
extern const uint8_t deskpal_prop_lantern[DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE];
extern const uint8_t deskpal_sprite_eat_0[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_eat_1[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_eat_2[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
extern const uint8_t deskpal_sprite_eat_3[DESKPAL_CHAR_W * DESKPAL_CHAR_H];
const uint8_t *deskpal_sprite_data(deskpal_sprite_id_t id);
const uint16_t *deskpal_sprite_palette(deskpal_sprite_id_t id);
int deskpal_sprite_palette_len(deskpal_sprite_id_t id);
const uint8_t *deskpal_badge_data(deskpal_badge_id_t id);
const uint16_t *deskpal_badge_palette(void);
const uint8_t *deskpal_bg_data(deskpal_bg_id_t id);
const uint16_t *deskpal_bg_palette(deskpal_bg_id_t id);

#ifdef __cplusplus
}
#endif
