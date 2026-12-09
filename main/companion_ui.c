#include "companion_ui.h"

#include <stdio.h>
#include <string.h>

#include "companion_progress.h"
#include "companion_pet.h"
#include "companion_timer.h"
#include "companion_behavior.h"
#include "config_store.h"
#include "deskpal_font.h"
#include "deskpal_sprites.h"
#include "esp_timer.h"
#include "lcd.h"

static uint16_t hud_text_color(void)
{
    /* Approved HUD color #FFECD6. Stage, time, today, and streak share it. */
    return lcd_rgb(255, 236, 214);
}

static uint16_t phase_background(companion_phase_t phase)
{
    switch (phase) {
    case COMPANION_PHASE_FOCUS: return DESKPAL_BG_FOCUS;
    case COMPANION_PHASE_BREAK: return DESKPAL_BG_BREAK;
    case COMPANION_PHASE_CELEBRATE: return DESKPAL_BG_COMPLETE;
    case COMPANION_PHASE_STANDBY: return DESKPAL_BG_STANDBY;
    case COMPANION_PHASE_COMPANION: return DESKPAL_BG_BREAK;
    default: return DESKPAL_BG_BREAK;
    }
}

static deskpal_sprite_id_t phase_sprite(companion_phase_t phase)
{
    switch (phase) {
    case COMPANION_PHASE_FOCUS: return DESKPAL_SPRITE_FOCUS;
    case COMPANION_PHASE_BREAK: return DESKPAL_SPRITE_BREAK;
    case COMPANION_PHASE_CELEBRATE: return DESKPAL_SPRITE_COMPLETE;
    case COMPANION_PHASE_STANDBY: return DESKPAL_SPRITE_STANDBY;
    case COMPANION_PHASE_COMPANION: return DESKPAL_SPRITE_BABY;
    default: return DESKPAL_SPRITE_BABY;
    }
}

static deskpal_sprite_id_t stage_sprite(uint8_t stage, bool blink)
{
    switch ((companion_pet_stage_t)stage) {
    case COMPANION_PET_STAGE_CHILD: return blink ? DESKPAL_SPRITE_CHILD_BLINK : DESKPAL_SPRITE_CHILD;
    case COMPANION_PET_STAGE_TEEN:  return blink ? DESKPAL_SPRITE_TEEN_BLINK  : DESKPAL_SPRITE_TEEN;
    case COMPANION_PET_STAGE_ADULT: return blink ? DESKPAL_SPRITE_ADULT_BLINK : DESKPAL_SPRITE_ADULT;
    default:                        return blink ? DESKPAL_SPRITE_BABY_BLINK  : DESKPAL_SPRITE_BABY;
    }
}

static deskpal_sprite_id_t pet_action_sprite(companion_pet_action_t action, bool frame2)
{
    switch (action) {
    case COMPANION_PET_ACTION_FEED:     return frame2 ? DESKPAL_SPRITE_ACTION_FEED_2  : DESKPAL_SPRITE_ACTION_FEED;
    case COMPANION_PET_ACTION_MEDICINE: return frame2 ? DESKPAL_SPRITE_ACTION_MEDICINE_2 : DESKPAL_SPRITE_ACTION_MEDICINE;
    case COMPANION_PET_ACTION_PLAY:     return frame2 ? DESKPAL_SPRITE_ACTION_PLAY_2  : DESKPAL_SPRITE_ACTION_PLAY;
    case COMPANION_PET_ACTION_CLEAN:    return frame2 ? DESKPAL_SPRITE_ACTION_CLEAN_2 : DESKPAL_SPRITE_ACTION_CLEAN;
    default: return DESKPAL_SPRITE_BABY;
    }
}

static void draw_pixel_char(int x, int y, char ch, int scale, uint16_t color)
{
    const uint8_t *glyph = deskpal_font_glyph(ch);
    for (int row = 0; row < DESKPAL_FONT_H; row++) {
        uint8_t bits = glyph[row];
        for (int col = 0; col < DESKPAL_FONT_W; col++) {
            if ((bits & (0x80u >> col)) == 0) continue;
            int px = x + col * scale;
            int py = y + row * scale;
            if (scale == 1) {
                lcd_set_pixel(px, py, color);
            } else {
                lcd_fill_rect(px, py, scale, scale, color);
            }
        }
    }
}

static void draw_pixel_text(int x, int y, const char *value, int scale, uint16_t color)
{
    if (!value) return;
    int advance = DESKPAL_FONT_W * scale;
    uint16_t shadow = lcd_rgb(28, 18, 10);
    for (int i = 0; value[i]; i++) {
        draw_pixel_char(x + i * advance + 1, y + 1, value[i], scale, shadow);
        draw_pixel_char(x + i * advance, y, value[i], scale, color);
    }
}

static void draw_centered_pixel_text(int cx, int cy, const char *value, int scale, uint16_t color)
{
    if (!value) return;
    int w = (int)strlen(value) * DESKPAL_FONT_W * scale;
    int h = DESKPAL_FONT_H * scale;
    draw_pixel_text(cx - w / 2, cy - h / 2, value, scale, color);
}

static void draw_bond_heart(int x0, int y0, int fill_state);

typedef enum {
    TIME_SLOT_MORNING = 0,   /* 06:00-10:59 */
    TIME_SLOT_AFTERNOON,     /* 11:00-16:59 */
    TIME_SLOT_SUNSET,        /* 17:00-19:59 */
    TIME_SLOT_EVENING,       /* 20:00-05:59 */
} time_slot_t;

static time_slot_t companion_time_slot(const companion_state_t *state)
{
    if (!state || !state->time_valid || state->clock[0] < '0' || state->clock[0] > '2' ||
        state->clock[1] < '0' || state->clock[1] > '9') {
        return TIME_SLOT_AFTERNOON;
    }
    int hr = (state->clock[0] - '0') * 10 + (state->clock[1] - '0');
    if (hr >= 6 && hr <= 10) return TIME_SLOT_MORNING;
    if (hr >= 11 && hr <= 16) return TIME_SLOT_AFTERNOON;
    if (hr >= 17 && hr <= 19) return TIME_SLOT_SUNSET;
    return TIME_SLOT_EVENING;
}

static uint16_t companion_bg_color(const companion_state_t *state)
{
    if (!state) return DESKPAL_BG_BREAK;
    if (state->phase != COMPANION_PHASE_COMPANION) return phase_background(state->phase);
    switch (companion_time_slot(state)) {
    case TIME_SLOT_MORNING:   return lcd_rgb(64, 122, 108);
    case TIME_SLOT_AFTERNOON: return DESKPAL_BG_BREAK;
    case TIME_SLOT_SUNSET:    return lcd_rgb(110, 74, 62);
    case TIME_SLOT_EVENING:   return lcd_rgb(30, 44, 70);
    default:                  return DESKPAL_BG_BREAK;
    }
}

static uint16_t companion_shadow_color(const companion_state_t *state)
{
    if (state->phase == COMPANION_PHASE_FOCUS) return lcd_rgb(48, 22, 12);
    if (state->phase == COMPANION_PHASE_STANDBY) return lcd_rgb(4, 10, 22);
    if (state->phase == COMPANION_PHASE_CELEBRATE) return lcd_rgb(166, 118, 30);
    if (state->phase == COMPANION_PHASE_COMPANION) {
        switch (companion_time_slot(state)) {
        case TIME_SLOT_MORNING:   return lcd_rgb(40, 86, 74);
        case TIME_SLOT_SUNSET:    return lcd_rgb(74, 46, 38);
        case TIME_SLOT_EVENING:   return lcd_rgb(16, 26, 46);
        default:                  return lcd_rgb(42, 78, 60);
        }
    }
    return lcd_rgb(42, 78, 60);
}

static int companion_month(const companion_state_t *state)
{
    /* state->date is formatted like "Sun 11/29". Fallback to Autumn (11). */
    if (!state || !state->time_valid) return 11;
    const char *slash = strchr(state->date, '/');
    if (!slash || slash - state->date < 2) return 11;
    char a = slash[-2], b = slash[-1];
    if (a < '0' || a > '1' || b < '0' || b > '9') return 11;
    int m = (a - '0') * 10 + (b - '0');
    return (m >= 1 && m <= 12) ? m : 11;
}

static void draw_seasonal_particles(const companion_state_t *state, uint32_t tick10)
{
    int m = companion_month(state);
    if (m >= 3 && m <= 5) {
        /* Spring: 3 delicate drifting pink blossom petals. */
        uint16_t petal = lcd_rgb(245, 194, 206);
        for (int i = 0; i < 3; i++) {
            int y = 32 + (int)(((tick10 * 2u) + (uint32_t)i * 47u) % 136u);
            int x = 22 + (int)(((tick10 + (uint32_t)i * 79u) * 2u) % 196u);
            lcd_fill_rect(x, y, 3, 2, petal);
        }
    } else if (m >= 6 && m <= 8) {
        /* Summer: 2 gentle warm-lime fireflies drifting near window edges. */
        uint16_t glow = lcd_rgb(186, 240, 152);
        static const int fx[2] = {28, 208};
        for (int i = 0; i < 2; i++) {
            if (((tick10 / 4u + (uint32_t)i * 3u) % 5u) == 0u) continue;
            int y = 76 + (int)(((tick10 + (uint32_t)i * 23u) % 36u));
            int x = fx[i] + (((tick10 / 3u + (uint32_t)i) & 1u) ? 2 : -2);
            lcd_fill_rect(x, y, 2, 2, glow);
        }
    } else if (m >= 9 && m <= 11) {
        /* Autumn (tangerine season!): 2 slow golden leaves drifting diagonally. */
        uint16_t leaf = lcd_rgb(236, 184, 92);
        uint16_t vein = lcd_rgb(184, 122, 46);
        for (int i = 0; i < 2; i++) {
            int y = 34 + (int)(((tick10 * 2u) + (uint32_t)i * 68u) % 134u);
            int x = 26 + (int)(((tick10 + (uint32_t)i * 104u) * 2u) % 188u);
            lcd_fill_rect(x, y, 4, 2, leaf);
            lcd_set_pixel(x + 1, y + 1, vein);
        }
    } else {
        /* Winter: 3 soft quiet snowflakes drifting slowly down. */
        uint16_t snow = lcd_rgb(220, 234, 248);
        for (int i = 0; i < 3; i++) {
            int y = 30 + (int)(((tick10) + (uint32_t)i * 49u) % 138u);
            int x = 24 + (int)(((uint32_t)i * 82u + ((tick10 / 4u) & 3u) * 2u) % 192u);
            lcd_fill_rect(x, y, 2, 2, snow);
        }
    }
}

/* Tint a 64-color RGB565 background palette in real time for day-night atmosphere. */
static void tint_bg_palette(const uint16_t *src, uint16_t *dst,
                            int r_pct, int g_pct, int b_pct, int b_add)
{
    for (int i = 0; i < DESKPAL_STORY_PALETTE_LEN; i++) {
        uint16_t c = src[i];
        int r = ((c >> 11) & 0x1F) * 255 / 31;
        int g = ((c >> 5)  & 0x3F) * 255 / 63;
        int b = (c & 0x1F) * 255 / 31;
        r = (r * r_pct) / 100;
        g = (g * g_pct) / 100;
        b = (b * b_pct) / 100 + b_add;
        if (r > 255) r = 255;
        if (g > 255) g = 255;
        if (b > 255) b = 255;
        dst[i] = lcd_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b);
    }
}

static void draw_storybook_background(const companion_state_t *state)
{
    if (!state) return;
    if (state->phase == COMPANION_PHASE_FOCUS || state->phase == COMPANION_PHASE_CELEBRATE) {
        lcd_clear(phase_background(state->phase));
        return;
    }
    deskpal_bg_id_t bg_id = DESKPAL_BG_ID_BABY;
    switch ((companion_pet_stage_t)state->pet.stage) {
    case COMPANION_PET_STAGE_CHILD: bg_id = DESKPAL_BG_ID_CHILD; break;
    case COMPANION_PET_STAGE_TEEN:  bg_id = DESKPAL_BG_ID_TEEN;  break;
    case COMPANION_PET_STAGE_ADULT: bg_id = DESKPAL_BG_ID_ADULT; break;
    default:                        bg_id = DESKPAL_BG_ID_BABY;  break;
    }
    const uint8_t *bg_px = deskpal_bg_data(bg_id);
    const uint16_t *bg_pal = deskpal_bg_palette(bg_id);
    if (!bg_px || !bg_pal) {
        lcd_clear(companion_bg_color(state));
        return;
    }
    uint16_t tinted[DESKPAL_STORY_PALETTE_LEN];
    if (state->phase == COMPANION_PHASE_STANDBY) {
        tint_bg_palette(bg_pal, tinted, 22, 28, 46, 6);
    } else {
        switch (companion_time_slot(state)) {
        case TIME_SLOT_MORNING:   tint_bg_palette(bg_pal, tinted, 100, 104, 102, 0); break;
        case TIME_SLOT_SUNSET:    tint_bg_palette(bg_pal, tinted, 106, 82, 68, 0);   break;
        case TIME_SLOT_EVENING:   tint_bg_palette(bg_pal, tinted, 38, 45, 72, 14);   break;
        default:                  memcpy(tinted, bg_pal, sizeof(tinted));            break;
        }
        /* Subtle ambient weather color grading (pure atmosphere, never affects stats). */
        if (state->phase == COMPANION_PHASE_COMPANION) {
            uint16_t wx_pal[DESKPAL_STORY_PALETTE_LEN];
            if (state->weather == COMPANION_WEATHER_CLOUDY) {
                tint_bg_palette(tinted, wx_pal, 92, 94, 97, 2);
                memcpy(tinted, wx_pal, sizeof(tinted));
            } else if (state->weather == COMPANION_WEATHER_RAIN) {
                tint_bg_palette(tinted, wx_pal, 80, 88, 102, 8);
                memcpy(tinted, wx_pal, sizeof(tinted));
            } else if (state->weather == COMPANION_WEATHER_SNOW) {
                tint_bg_palette(tinted, wx_pal, 94, 98, 108, 10);
                memcpy(tinted, wx_pal, sizeof(tinted));
            }
        }
    }
    /* Transparent index 255 -> opaque 240x240 full-screen blit. */
    lcd_blit_indexed(0, 0, DESKPAL_BG_W, DESKPAL_BG_H,
                     bg_px, tinted, DESKPAL_STORY_PALETTE_LEN, 255);
}

/* Right-side windowsill/garden invitation item tracker (pure visual persistence). */
typedef struct {
    deskpal_badge_id_t item;
    uint32_t expire_tick;
    uint8_t last_action_sec;
} sill_item_t;

static sill_item_t s_sill;

static void update_and_draw_sill_item(const companion_state_t *state, uint32_t tick10)
{
    if (!state || state->phase == COMPANION_PHASE_FOCUS ||
        state->phase == COMPANION_PHASE_CELEBRATE ||
        state->phase == COMPANION_PHASE_STANDBY) {
        return;
    }
    /* Trigger right-side invitation item on CHILD+ care actions. */
    if (state->pet.stage >= COMPANION_PET_STAGE_CHILD &&
        state->pet_action_seconds > 0 &&
        state->pet_action_result == COMPANION_PET_ACTION_OK &&
        state->pet_action_seconds > s_sill.last_action_sec) {
        if (state->pet_action == COMPANION_PET_ACTION_FEED) {
            s_sill.item = DESKPAL_BADGE_SILL_BOWL;
            s_sill.expire_tick = tick10 + 90u; /* 9s */
        } else if (state->pet_action == COMPANION_PET_ACTION_PLAY) {
            s_sill.item = DESKPAL_BADGE_SILL_BALL;
            s_sill.expire_tick = tick10 + 160u; /* 16s */
        } else if (state->pet_action == COMPANION_PET_ACTION_MEDICINE) {
            s_sill.item = DESKPAL_BADGE_SILL_CANDY;
            s_sill.expire_tick = tick10 + 70u; /* 7s */
        }
    }
    s_sill.last_action_sec = state->pet_action_seconds;
    if (s_sill.item >= DESKPAL_BADGE_SILL_BOWL &&
        s_sill.item <= DESKPAL_BADGE_SILL_CANDY &&
        (int32_t)(s_sill.expire_tick - tick10) > 0) {
        const uint8_t *px = deskpal_badge_data(s_sill.item);
        const uint16_t *pal = deskpal_badge_palette();
        if (px && pal) {
            lcd_blit_indexed(192, 142, DESKPAL_PILL_SIZE, DESKPAL_PILL_SIZE,
                             px, pal, DESKPAL_PALETTE_LEN, DESKPAL_TRANSPARENT_INDEX);
        }
    }
}

/* Tiny 32x32 pixel-art windowsill keepsake resting in the bottom-left corner once ADULT. */
static void draw_windowsill_prop(const companion_state_t *state, uint32_t tick10)
{
    (void)tick10;
    if (!state || state->phase != COMPANION_PHASE_COMPANION) return;
    if (state->pet.stage < COMPANION_PET_STAGE_ADULT ||
        state->pet.personality == COMPANION_PET_PERSONALITY_NONE) return;
    deskpal_badge_id_t bid = DESKPAL_BADGE_COUNT;
    switch ((companion_pet_personality_t)state->pet.personality) {
    case COMPANION_PET_PERSONALITY_SCHOLAR:   bid = DESKPAL_BADGE_PROP_BOOKS;   break;
    case COMPANION_PET_PERSONALITY_FOODIE:    bid = DESKPAL_BADGE_PROP_TEACUP;  break;
    case COMPANION_PET_PERSONALITY_CUDDLY:    bid = DESKPAL_BADGE_PROP_DAISY;   break;
    case COMPANION_PET_PERSONALITY_NIGHT_OWL: bid = DESKPAL_BADGE_PROP_LANTERN; break;
    default: break;
    }
    if (bid == DESKPAL_BADGE_COUNT) return;
    const uint8_t *px = deskpal_badge_data(bid);
    const uint16_t *pal = deskpal_badge_palette();
    if (px && pal) {
        lcd_blit_indexed(14, 142, DESKPAL_PILL_SIZE, DESKPAL_PILL_SIZE,
                         px, pal, DESKPAL_PALETTE_LEN, DESKPAL_TRANSPARENT_INDEX);
    }
}

/* Subtle real-time weather particles (rain streaks / snow) in Companion Mode. */
static void draw_weather_particles(const companion_state_t *state, uint32_t tick10)
{
    if (!state || state->phase != COMPANION_PHASE_COMPANION) return;
    if (state->weather == COMPANION_WEATHER_RAIN) {
        uint16_t drop = lcd_rgb(176, 206, 236);
        uint16_t tip = lcd_rgb(220, 236, 250);
        for (int i = 0; i < 14; i++) {
            int y = 26 + (int)(((tick10 * 7u) + (uint32_t)i * 29u) % 150u);
            int x = 14 + (int)(((uint32_t)i * 37u + 240u - ((tick10 * 2u) % 240u)) % 214u);
            lcd_set_pixel(x, y, drop);
            lcd_set_pixel(x - 1, y + 2, drop);
            lcd_set_pixel(x - 1, y + 3, tip);
            lcd_set_pixel(x - 2, y + 5, tip);
        }
        /* Gentle puddle ripples on outdoor grass/garden for CHILD+. */
        if (state->pet.stage >= COMPANION_PET_STAGE_CHILD) {
            static const int rx[3] = {42, 168, 204};
            static const int ry[3] = {168, 172, 166};
            uint16_t rip = lcd_rgb(184, 214, 240);
            for (int i = 0; i < 3; i++) {
                uint32_t ph = (tick10 + (uint32_t)i * 7u) % 14u;
                if (ph < 4u) {
                    int w = 4 + (int)ph * 2;
                    lcd_fill_rect(rx[i] - w / 2, ry[i], w, 1, rip);
                }
            }
        }
    } else if (state->weather == COMPANION_WEATHER_SNOW) {
        uint16_t flk1 = lcd_rgb(236, 244, 255);
        uint16_t flk2 = lcd_rgb(206, 224, 246);
        for (int i = 0; i < 10; i++) {
            int y = 26 + (int)(((tick10 * 2u) + (uint32_t)i * 31u) % 150u);
            int sway = (((tick10 / 4u + (uint32_t)i) & 3u) < 2u) ? 2 : -2;
            int x = 16 + (int)(((uint32_t)i * 43u) % 208u) + sway;
            int sz = (i & 1) ? 2 : 3;
            lcd_fill_rect(x, y, sz, sz, (i & 1) ? flk2 : flk1);
        }
    }
}

/* Subtle day-night sky accents behind the pet in Companion & Standby Modes. */
static void draw_companion_atmosphere(const companion_state_t *state, uint32_t tick10)
{
    if (!state) return;
    if (state->phase == COMPANION_PHASE_STANDBY) {
        /* Ultra-soft slow-twinkling distant stars for cozy bedside sleep mode. */
        static const int nsx[6] = {28, 70, 178, 214, 38, 202};
        static const int nsy[6] = {46, 36, 44, 62, 118, 128};
        uint16_t dim = lcd_rgb(22, 34, 60);
        uint16_t soft = lcd_rgb(48, 68, 108);
        for (int i = 0; i < 6; i++) {
            bool tw = ((tick10 / 8u + (uint32_t)i * 5u) % 11u) == 0u;
            lcd_fill_rect(nsx[i], nsy[i], 2, 2, tw ? soft : dim);
        }
        return;
    }
    if (state->phase != COMPANION_PHASE_COMPANION) return;
    time_slot_t slot = companion_time_slot(state);
    if (slot == TIME_SLOT_EVENING) {
        /* Calm twilight stars + tiny crescent moon in top-right sky (clear of HUD). */
        static const int sx[6] = {26, 62, 174, 212, 34, 204};
        static const int sy[6] = {44, 38, 42, 54, 92, 98};
        uint16_t dim = lcd_rgb(90, 112, 152);
        uint16_t bright = lcd_rgb(245, 228, 170);
        for (int i = 0; i < 6; i++) {
            bool tw = ((tick10 / 4u + (uint32_t)i * 3u) % 7u) == 0u;
            uint16_t c = tw ? bright : dim;
            lcd_fill_rect(sx[i], sy[i], 2, 2, c);
            if (tw) {
                lcd_set_pixel(sx[i] - 1, sy[i], dim);
                lcd_set_pixel(sx[i] + 2, sy[i], dim);
            }
        }
        uint16_t moon = lcd_rgb(245, 214, 130);
        uint16_t sky = companion_bg_color(state);
        lcd_fill_ellipse(196, 46, 7, 7, moon);
        lcd_fill_ellipse(199, 44, 6, 6, sky);
        if (state->weather == COMPANION_WEATHER_RAIN || state->weather == COMPANION_WEATHER_SNOW) {
            draw_weather_particles(state, tick10);
        } else {
            draw_seasonal_particles(state, tick10);
        }
        draw_windowsill_prop(state, tick10);
        update_and_draw_sill_item(state, tick10);
        return;
    }

    if (state->weather == COMPANION_WEATHER_RAIN || state->weather == COMPANION_WEATHER_SNOW) {
        draw_weather_particles(state, tick10);
    } else {
        /* Subtle warm sunlit / sunset dust motes + seasonal particles. */
        uint16_t mote = (slot == TIME_SLOT_SUNSET) ? lcd_rgb(232, 174, 110) : lcd_rgb(255, 240, 200);
        static const int mx[3] = {32, 206, 46};
        for (int i = 0; i < 3; i++) {
            int my = 152 - (int)(((tick10 / 2u) + (uint32_t)i * 37u) % 90u);
            lcd_fill_rect(mx[i], my, 2, 2, mote);
        }
        draw_seasonal_particles(state, tick10);
    }
    draw_windowsill_prop(state, tick10);
    update_and_draw_sill_item(state, tick10);
}

typedef enum {
    VIG_NONE = 0,
    VIG_STROLL_LEFT,
    VIG_STROLL_RIGHT,
    VIG_HAPPY_HOP,
    VIG_YAWN,
    VIG_PEEK_RIGHT,
    VIG_PERSONALITY,
    VIG_WINDOW_GAZE,
    VIG_BABY_CURIOUS,
    VIG_GAZE,
    VIG_NAP,
    VIG_REST,
    VIG_GROOM,
} idle_vignette_t;

typedef struct {
    idle_vignette_t kind;
    uint32_t start_tick;
    uint32_t duration;
} vignette_ctrl_t;

static vignette_ctrl_t s_vig;
static companion_behavior_t s_behavior;

static void draw_floating_hearts(int cx, int top_y, uint32_t elapsed)
{
    /* 2 cute coral hearts drifting gently upward from above the pet's head. */
    int y1 = top_y - (int)((elapsed * 2u) % 24u);
    int y2 = top_y + 6 - (int)(((elapsed + 8u) * 2u) % 24u);
    if (y1 >= 26) draw_bond_heart(cx - 26, y1, 2);
    if (y2 >= 26) draw_bond_heart(cx + 18, y2, 2);
}

static void draw_yawn_bubble(int cx, int top_y, uint32_t elapsed)
{
    uint16_t cream = lcd_rgb(255, 236, 214);
    uint16_t outline = lcd_rgb(49, 23, 5);
    int lift = (int)((elapsed / 3u) % 8u);
    int bx = cx + 36;
    int by = top_y + 12 - lift;
    lcd_fill_ellipse(bx, by, 5, 5, outline);
    lcd_fill_ellipse(bx, by, 3, 3, cream);
    lcd_fill_ellipse(bx - 9, by + 10, 3, 3, outline);
    lcd_fill_ellipse(bx - 9, by + 10, 2, 2, cream);
}

static void draw_personality_prop(uint8_t personality, int cx, int top_y, uint32_t elapsed)
{
    uint16_t outline = lcd_rgb(49, 23, 5);
    uint16_t cream   = lcd_rgb(255, 236, 214);
    uint16_t gold    = lcd_rgb(245, 208, 127);
    if (personality == COMPANION_PET_PERSONALITY_SCHOLAR) {
        /* Cute tiny open pixel book in front of the pet with turning page shimmer. */
        int bx = cx - 16;
        int by = top_y + 108;
        lcd_fill_rect(bx, by, 32, 13, outline);
        lcd_fill_rect(bx + 2, by + 2, 13, 9, cream);
        lcd_fill_rect(bx + 17, by + 2, 13, 9, cream);
        lcd_fill_rect(bx + 4, by + 4, 9, 1, outline);
        lcd_fill_rect(bx + 4, by + 7, 7, 1, outline);
        int page_x = ((elapsed / 4u) & 1u) ? (bx + 19) : (bx + 21);
        lcd_fill_rect(page_x, by + 4, 8, 1, outline);
        lcd_fill_rect(bx + 19, by + 7, 9, 1, outline);
    } else if (personality == COMPANION_PET_PERSONALITY_FOODIE) {
        /* Thought bubble with a tiny pixel onigiri floating above! */
        int lift = (int)((elapsed / 3u) % 6u);
        int bx = cx + 38;
        int by = top_y + 12 - lift;
        lcd_fill_ellipse(bx, by, 12, 10, outline);
        lcd_fill_ellipse(bx, by, 10, 8, cream);
        lcd_fill_ellipse(bx - 12, by + 11, 3, 3, outline);
        lcd_fill_ellipse(bx - 12, by + 11, 2, 2, cream);
        /* Tiny onigiri inside bubble */
        lcd_fill_triangle(bx, by - 5, bx - 5, by + 4, bx + 5, by + 4, outline);
        lcd_fill_triangle(bx, by - 3, bx - 4, by + 3, bx + 4, by + 3, cream);
        lcd_fill_rect(bx - 2, by + 1, 5, 3, outline);
    } else if (personality == COMPANION_PET_PERSONALITY_NIGHT_OWL) {
        /* Orbiting golden pixel stars! */
        for (int i = 0; i < 3; i++) {
            uint32_t ph = (elapsed + (uint32_t)i * 8u) % 24u;
            int sx = cx + ((int)ph - 12) * 3;
            int sy = top_y + 6 + (((i & 1) ? 1 : -1) * (int)((ph % 6u)));
            lcd_fill_rect(sx - 2, sy, 5, 1, gold);
            lcd_fill_rect(sx, sy - 2, 1, 5, gold);
        }
    }
}

/* Advance autonomous idle vignettes and output offset/sprite overrides. */
static idle_vignette_t behavior_vignette(companion_behavior_id_t id, int8_t direction)
{
    switch (id) {
    case COMPANION_BEHAVIOR_LOOK_AT_USER:   return VIG_WINDOW_GAZE;
    case COMPANION_BEHAVIOR_WINDOW_WATCH:   return VIG_GAZE;
    case COMPANION_BEHAVIOR_PEEK:           return VIG_PEEK_RIGHT;
    case COMPANION_BEHAVIOR_WEATHER_WATCH:  return VIG_GAZE;
    case COMPANION_BEHAVIOR_SNACK_LOOK:     return VIG_GAZE;
    case COMPANION_BEHAVIOR_SILL_INSPECT:   return VIG_PEEK_RIGHT;
    case COMPANION_BEHAVIOR_GROOM:          return VIG_GROOM;
    case COMPANION_BEHAVIOR_RETURN_TO_SAFE: return VIG_REST;
    case COMPANION_BEHAVIOR_REVERSE_CARE:  return VIG_WINDOW_GAZE;
    case COMPANION_BEHAVIOR_WANDER:
        return direction < 0 ? VIG_STROLL_LEFT : VIG_STROLL_RIGHT;
    case COMPANION_BEHAVIOR_SELF_PLAY:
    case COMPANION_BEHAVIOR_REACT_TO_CARE:  return VIG_HAPPY_HOP;
    case COMPANION_BEHAVIOR_NAP:            return VIG_NAP;
    case COMPANION_BEHAVIOR_YAWN:           return VIG_YAWN;
    case COMPANION_BEHAVIOR_PERSONALITY_RITUAL: return VIG_PERSONALITY;
    case COMPANION_BEHAVIOR_POT_CURIOUS:    return VIG_BABY_CURIOUS;
    default:                                return VIG_NONE;
    }
}

static void update_idle_vignette(const companion_state_t *state, uint32_t tick10,
                                 const companion_behavior_view_t *behavior,
                                 int *dx_out, int *dy_out,
                                 int *zoom_pct_out,
                                 deskpal_sprite_id_t *id_inout,
                                 bool *extra_sparkles_out,
                                 bool *show_hearts_out,
                                 bool *show_yawn_out,
                                 bool *show_personality_prop_out,
                                 uint32_t *vig_elapsed_out)
{
    *zoom_pct_out = 100;
    if (!behavior || behavior->id == COMPANION_BEHAVIOR_SETTLE ||
        behavior->duration_ms == 0u) {
        s_vig.kind = VIG_NONE;
        return;
    }

    s_vig.kind = behavior_vignette((companion_behavior_id_t)behavior->id,
                                   behavior->direction);
    if (s_vig.kind == VIG_NONE) return;

    uint32_t el = behavior->elapsed_ms / 100u;
    s_vig.start_tick = tick10 > el ? tick10 - el : 0u;
    s_vig.duration = behavior->duration_ms / 100u;
    if (s_vig.duration > 0u && el >= s_vig.duration) el = s_vig.duration - 1u;
    *vig_elapsed_out = el;
    uint8_t st = state->pet.stage;
    switch (s_vig.kind) {
    case VIG_BABY_CURIOUS: {
        *id_inout = DESKPAL_SPRITE_BABY_CURIOUS;
        *dx_out = ((el / 8u) & 1u) ? 1 : -1;
        break;
    }
    case VIG_GAZE: {
        *id_inout = DESKPAL_SPRITE_GAZE;
        *dx_out = behavior->direction * 8;
        break;
    }
    case VIG_REST: {
        *dy_out = 1;
        break;
    }
    case VIG_GROOM: {
        *id_inout = ((el / 6u) & 1u) ? DESKPAL_SPRITE_ACTION_CLEAN_2
                                     : DESKPAL_SPRITE_ACTION_CLEAN;
        break;
    }
    case VIG_NAP: {
        *id_inout = ((el / 6u) & 1u) ? DESKPAL_SPRITE_SLEEP_2 : DESKPAL_SPRITE_SLEEP;
        *dy_out = 1;
        break;
    }
    case VIG_WINDOW_GAZE: {
        /* Smoothly step up close to the screen glass (100% -> 116%) and look at you! */
        int z = 116;
        if (el < 12u) z = 100 + (int)((el * 16u) / 12u);
        else if (el >= 44u) z = 100 + (int)(((s_vig.duration - el) * 16u) / 12u);
        *zoom_pct_out = z;
        *dy_out = (z - 100) / 3;
        *id_inout = ((el % 22u) < 2u) ? stage_sprite(st, true) : DESKPAL_SPRITE_GAZE;
        if (el >= 14u && el < 42u && state->pet.bond >= 100u) *show_hearts_out = true;
        break;
    }
    case VIG_STROLL_LEFT:
    case VIG_STROLL_RIGHT: {
        int dir = (s_vig.kind == VIG_STROLL_LEFT) ? -1 : 1;
        int max_d = (st == COMPANION_PET_STAGE_CHILD) ? 22 : 36;
        uint32_t leg = (st == COMPANION_PET_STAGE_CHILD) ? 11u : 18u;
        uint32_t pause_end = s_vig.duration - leg;
        int dist = 0;
        bool walking = false;
        if (el < leg) {
            dist = (int)(el * 2u);
            walking = true;
            *id_inout = (dir < 0) ? DESKPAL_SPRITE_WALK_LEFT : DESKPAL_SPRITE_WALK_RIGHT;
        } else if (el < pause_end) {
            dist = max_d;
        } else {
            dist = (int)((s_vig.duration - el) * 2u);
            walking = true;
            *id_inout = (dir < 0) ? DESKPAL_SPRITE_WALK_RIGHT : DESKPAL_SPRITE_WALK_LEFT;
        }
        if (dist > max_d) dist = max_d;
        *dx_out = dir * dist;
        if (walking) {
            static const int step_hop[4] = {0, -3, -4, -1};
            *dy_out = step_hop[el % 4u];
        }
        break;
    }
    case VIG_HAPPY_HOP: {
        if (st == COMPANION_PET_STAGE_BABY) {
            *id_inout = DESKPAL_SPRITE_BABY_HAPPY2;
            *dx_out = ((el / 4u) & 1u) ? 1 : -1;
            *show_hearts_out = true;
        } else {
            static const int joy_hop[8] = {0, -4, -6, -4, -1, 0, 0, 0};
            *dy_out = joy_hop[el % 8u];
            *id_inout = ((el / 4u) & 1u) ? DESKPAL_SPRITE_ENERGETIC_2 : DESKPAL_SPRITE_ENERGETIC;
            *extra_sparkles_out = true;
            *show_hearts_out = true;
        }
        break;
    }
    case VIG_YAWN: {
        /* 0..1.0s close eyes, 1.0..3.8s dedicated big yawn, 3.8..4.8s blink awake */
        if (el < 10u || el >= 38u) {
            *id_inout = DESKPAL_SPRITE_SLEEP;
            *dy_out = 1;
        } else {
            *id_inout = DESKPAL_SPRITE_YAWN;
            *dy_out = -1;
            *show_yawn_out = true;
        }
        break;
    }
    case VIG_PEEK_RIGHT: {
        /* Trot to right edge (+46px), peek curiously at viewer, then trot back! */
        int dist = 0;
        if (el < 16u) {
            dist = (int)(el * 3u);
            *id_inout = DESKPAL_SPRITE_WALK_RIGHT;
        } else if (el < 48u) {
            dist = 46;
            *id_inout = DESKPAL_SPRITE_PEEK;
        } else {
            dist = (int)((s_vig.duration - el) * 3u);
            *id_inout = DESKPAL_SPRITE_WALK_LEFT;
        }
        if (dist > 46) dist = 46;
        *dx_out = dist;
        if (el >= 16u && el < 48u) {
            *dy_out = ((el / 6u) & 1u) ? -2 : 0;
        }
        break;
    }
    case VIG_PERSONALITY: {
        uint8_t p = state->pet.personality;
        if (p == COMPANION_PET_PERSONALITY_CUDDLY) {
            static const int love_hop[8] = {0, -3, -5, -3, 0, 0, -2, 0};
            *dy_out = love_hop[el % 8u];
            *id_inout = ((el / 5u) & 1u) ? DESKPAL_SPRITE_ENERGETIC_2 : DESKPAL_SPRITE_ENERGETIC;
            *show_hearts_out = true;
            *extra_sparkles_out = true;
        } else {
            if (p == COMPANION_PET_PERSONALITY_SCHOLAR) {
                *id_inout = ((el / 14u) & 1u) ? DESKPAL_SPRITE_FOCUS_BLINK : DESKPAL_SPRITE_FOCUS;
            } else if (p == COMPANION_PET_PERSONALITY_FOODIE) {
                *dy_out = ((el / 5u) & 1u) ? -2 : 0;
            } else if (p == COMPANION_PET_PERSONALITY_NIGHT_OWL) {
                *dy_out = ((el / 6u) & 1u) ? -2 : 0;
                *extra_sparkles_out = true;
            }
            *show_personality_prop_out = true;
        }
        break;
    }
    default:
        break;
    }
}

static bool is_joyful_state(const companion_state_t *state)
{
    if (state->phase == COMPANION_PHASE_CELEBRATE) return true;
    if (state->notice_seconds > 0 &&
        (state->notice == COMPANION_NOTICE_LEVEL_UP ||
         state->notice == COMPANION_NOTICE_GOAL_MET ||
         state->notice == COMPANION_NOTICE_CURED ||
         state->notice == COMPANION_NOTICE_BOND_UP ||
         state->notice == COMPANION_NOTICE_REUNION ||
         state->notice == COMPANION_NOTICE_FOCUS_WARMTH ||
         state->notice == COMPANION_NOTICE_FOCUS_BONUS))
        return true;
    if (state->pet_action_seconds > 0 &&
        state->pet_action_result == COMPANION_PET_ACTION_OK &&
        (state->pet_action == COMPANION_PET_ACTION_PLAY ||
         state->pet_action == COMPANION_PET_ACTION_FEED))
        return true;
    return false;
}

static bool is_rejected_action(const companion_state_t *state)
{
    return state->pet_action_seconds > 0 &&
           state->pet_action_result != COMPANION_PET_ACTION_OK &&
           state->pet_action_result != COMPANION_PET_ACTION_OVERFED;
}

static bool is_shiver_state(const companion_state_t *state)
{
    if (state->pet_action_seconds > 0 &&
        state->pet_action_result == COMPANION_PET_ACTION_OVERFED)
        return true;
    return state->vitality == COMPANION_VITALITY_SICK &&
           state->phase != COMPANION_PHASE_STANDBY;
}

static void draw_confetti(uint32_t tick10)
{
    static const int cx[8] = {26, 54, 86, 118, 150, 182, 206, 224};
    uint16_t cols[4] = {
        lcd_rgb(245, 208, 127), /* gold */
        lcd_rgb(245, 118, 122), /* coral */
        lcd_rgb(138, 224, 186), /* mint */
        lcd_rgb(255, 236, 214), /* cream */
    };
    for (int i = 0; i < 8; i++) {
        int y = 30 + (int)(((tick10 * 5u) + (uint32_t)i * 23u) % 145u);
        int x = cx[i] + ((((tick10 / 2u) + (uint32_t)i) & 1u) ? 2 : -2);
        lcd_fill_rect(x, y, 4, 3, cols[i & 3]);
    }
}

static void draw_pixel_note(int x, int y, uint16_t col)
{
    /* Tiny 6x8 pixel eighth-note ♪ */
    lcd_fill_rect(x + 3, y, 2, 6, col);
    lcd_fill_rect(x + 5, y, 2, 2, col);
    lcd_fill_rect(x, y + 5, 4, 3, col);
}

static void draw_care_vfx(const companion_state_t *state, int cx, int top_y, uint32_t tick10)
{
    if (state->pet_action_seconds == 0 ||
        state->pet_action_result != COMPANION_PET_ACTION_OK) return;
    if (state->pet_action == COMPANION_PET_ACTION_CLEAN) {
        /* Rising translucent-style soap bubbles around the pet. */
        uint16_t ring = lcd_rgb(168, 226, 232);
        uint16_t glint = lcd_rgb(255, 248, 238);
        static const int ox[4] = {-44, 42, -32, 34};
        for (int i = 0; i < 4; i++) {
            int y = top_y + 92 - (int)(((tick10 * 4u) + (uint32_t)i * 21u) % 82u);
            int x = cx + ox[i] + (((tick10 / 3u + (uint32_t)i) & 1u) ? 2 : -2);
            int r = (i & 1) ? 4 : 5;
            lcd_draw_arc(x, y, r, 0, 359, ring);
            lcd_fill_rect(x - r / 2, y - r / 2, 2, 2, glint);
        }
    } else if (state->pet_action == COMPANION_PET_ACTION_PLAY) {
        /* Dancing pixel music notes + floating hearts! */
        uint16_t gold = lcd_rgb(245, 208, 127);
        int ny1 = top_y + 18 - (int)((tick10 * 3u) % 24u);
        int ny2 = top_y + 26 - (int)(((tick10 + 5u) * 3u) % 24u);
        if (ny1 >= 26) draw_pixel_note(cx - 42, ny1, gold);
        if (ny2 >= 26) draw_pixel_note(cx + 36, ny2, gold);
        draw_floating_hearts(cx, top_y + 4, tick10);
    } else if (state->pet_action == COMPANION_PET_ACTION_MEDICINE) {
        /* Rising mint/gold recovery crosses. */
        uint16_t mint = lcd_rgb(122, 232, 178);
        static const int mx[3] = {-38, 38, 0};
        for (int i = 0; i < 3; i++) {
            int y = top_y + 70 - (int)(((tick10 * 3u) + (uint32_t)i * 22u) % 64u);
            int x = cx + mx[i];
            lcd_fill_rect(x - 3, y, 7, 2, mint);
            lcd_fill_rect(x, y - 3, 2, 7, mint);
        }
    }
}

static void draw_ambient_sparkles(uint32_t tick10)
{
    static const int sx[4] = {38, 198, 44, 194};
    static const int sy[4] = {64, 58, 142, 136};
    uint16_t gold = lcd_rgb(245, 208, 122);
    uint16_t cream = lcd_rgb(255, 240, 200);
    for (int i = 0; i < 4; i++) {
        uint32_t ph = (tick10 + (uint32_t)i * 5u) % 16u;
        if (ph < 4u) continue;
        int r = (ph < 8u || ph >= 13u) ? 2 : 4;
        uint16_t col = (r == 4) ? cream : gold;
        int cx = sx[i];
        int cy = sy[i] - (int)(ph / 4u);
        lcd_fill_rect(cx - r, cy, r * 2 + 1, 1, col);
        lcd_fill_rect(cx, cy - r, 1, r * 2 + 1, col);
    }
}

static int stage_scale_pct(uint8_t stage)
{
    switch ((companion_pet_stage_t)stage) {
    case COMPANION_PET_STAGE_BABY:  return 76;
    case COMPANION_PET_STAGE_CHILD: return 85;
    case COMPANION_PET_STAGE_TEEN:  return 93;
    case COMPANION_PET_STAGE_ADULT:
    default:                        return 100;
    }
}

/* Stage idle/blink sprites already carry their native stage proportions. */
static bool is_stage_native_sprite(deskpal_sprite_id_t id)
{
    switch (id) {
    case DESKPAL_SPRITE_BABY:
    case DESKPAL_SPRITE_CHILD:
    case DESKPAL_SPRITE_TEEN:
    case DESKPAL_SPRITE_ADULT:
    case DESKPAL_SPRITE_BABY_BLINK:
    case DESKPAL_SPRITE_BABY_CURIOUS:
    case DESKPAL_SPRITE_BABY_HAPPY2:
    case DESKPAL_SPRITE_CHILD_BLINK:
    case DESKPAL_SPRITE_TEEN_BLINK:
    case DESKPAL_SPRITE_ADULT_BLINK:
        return true;
    default:
        return false;
    }
}

static bool is_baby_potted_sprite(deskpal_sprite_id_t id)
{
    return id == DESKPAL_SPRITE_BABY ||
           id == DESKPAL_SPRITE_BABY_BLINK ||
           id == DESKPAL_SPRITE_BABY_CURIOUS ||
           id == DESKPAL_SPRITE_BABY_HAPPY2;
}

/*
 * Draw BABY potted sprout in 3 layers so the terracotta pot stays rock-solid on
 * the wooden desk while only the sprout + head gently bobs/wiggles in the soil:
 *   1) Fixed pot back-rim (y=59..76, x<46 or x>82) + rich soil backing
 *   2) Moving sprout & head (y<59, or y=59..76 inside x=46..82) at (sdx, sdy)
 *   3) Fixed front soil & terracotta pot body (y>=77) occluding chin cleanly
 */
static void blit_baby_potted_sprite(int base_x, int base_y,
                                    int sdx, int sdy,
                                    const uint8_t *sprite,
                                    const uint16_t *palette,
                                    int pal_len)
{
    if (!sprite || !palette) return;
    if (sdx < -2) sdx = -2;
    if (sdx > 2)  sdx = 2;
    if (sdy < -3) sdy = -3;
    if (sdy > 1)  sdy = 1;

    /* 1) Static pot back-rim + soil pocket backing behind the sprout chin. */
    uint16_t soil = lcd_rgb(106, 50, 25);
    lcd_fill_rect(base_x + 46, base_y + 73, 37, 5, soil);
    for (int y = 59; y < 77; y++) {
        const uint8_t *row = sprite + y * DESKPAL_CHAR_W;
        for (int x = 0; x < DESKPAL_CHAR_W; x++) {
            if (x >= 46 && x <= 82) continue;
            uint8_t idx = row[x];
            if (idx == DESKPAL_TRANSPARENT_INDEX || idx >= pal_len) continue;
            lcd_set_pixel(base_x + x, base_y + y, palette[idx]);
        }
    }

    /* 2) Moving sprout + face + emerald leaf inside the pot. */
    for (int y = 0; y < 77; y++) {
        const uint8_t *row = sprite + y * DESKPAL_CHAR_W;
        int x_start = (y < 59) ? 0 : 46;
        int x_end   = (y < 59) ? DESKPAL_CHAR_W - 1 : 82;
        for (int x = x_start; x <= x_end; x++) {
            uint8_t idx = row[x];
            if (idx == DESKPAL_TRANSPARENT_INDEX || idx >= pal_len) continue;
            lcd_set_pixel(base_x + x + sdx, base_y + y + sdy, palette[idx]);
        }
    }

    /* 3) Static front soil & terracotta pot body (never moves!). */
    for (int y = 77; y < DESKPAL_CHAR_H; y++) {
        const uint8_t *row = sprite + y * DESKPAL_CHAR_W;
        for (int x = 0; x < DESKPAL_CHAR_W; x++) {
            uint8_t idx = row[x];
            if (idx == DESKPAL_TRANSPARENT_INDEX || idx >= pal_len) continue;
            lcd_set_pixel(base_x + x, base_y + y, palette[idx]);
        }
    }
}

/* Map blink / 2-frame loop variants to their base group so micro-loops don't retrigger squash. */
static deskpal_sprite_id_t sprite_transition_group(deskpal_sprite_id_t id)
{
    switch (id) {
    case DESKPAL_SPRITE_BABY_BLINK:        return DESKPAL_SPRITE_BABY;
    case DESKPAL_SPRITE_BABY_CURIOUS:      return DESKPAL_SPRITE_BABY;
    case DESKPAL_SPRITE_BABY_HAPPY2:       return DESKPAL_SPRITE_BABY;
    case DESKPAL_SPRITE_CHILD_BLINK:       return DESKPAL_SPRITE_CHILD;
    case DESKPAL_SPRITE_TEEN_BLINK:        return DESKPAL_SPRITE_TEEN;
    case DESKPAL_SPRITE_ADULT_BLINK:       return DESKPAL_SPRITE_ADULT;
    case DESKPAL_SPRITE_FOCUS_BLINK:       return DESKPAL_SPRITE_FOCUS;
    case DESKPAL_SPRITE_SLEEP_2:           return DESKPAL_SPRITE_SLEEP;
    case DESKPAL_SPRITE_HUNGRY_2:          return DESKPAL_SPRITE_HUNGRY;
    case DESKPAL_SPRITE_SICK_2:            return DESKPAL_SPRITE_SICK;
    case DESKPAL_SPRITE_BORED_2:           return DESKPAL_SPRITE_BORED;
    case DESKPAL_SPRITE_DIRTY_2:           return DESKPAL_SPRITE_DIRTY;
    case DESKPAL_SPRITE_OVERFED_2:         return DESKPAL_SPRITE_OVERFED;
    case DESKPAL_SPRITE_ENERGETIC_2:       return DESKPAL_SPRITE_ENERGETIC;
    case DESKPAL_SPRITE_ACTION_FEED_2:     return DESKPAL_SPRITE_ACTION_FEED;
    case DESKPAL_SPRITE_ACTION_PLAY_2:     return DESKPAL_SPRITE_ACTION_PLAY;
    case DESKPAL_SPRITE_ACTION_CLEAN_2:    return DESKPAL_SPRITE_ACTION_CLEAN;
    case DESKPAL_SPRITE_ACTION_MEDICINE_2: return DESKPAL_SPRITE_ACTION_MEDICINE;
    default:                               return id;
    }
}

typedef struct {
    bool initialized;
    deskpal_sprite_id_t active_id;
    deskpal_sprite_id_t active_group;
    deskpal_sprite_id_t target_id;
    uint8_t step; /* 0=idle, 1=anticipation squash, 2=pop stretch, 3=settle */
    uint32_t last_tick;
} sprite_trans_t;

static sprite_trans_t s_trans;

static deskpal_sprite_id_t step_sprite_transition(deskpal_sprite_id_t desired_id,
                                                  uint32_t tick10,
                                                  int *squash_x_pct,
                                                  int *squash_y_pct)
{
    *squash_x_pct = 100;
    *squash_y_pct = 100;
    deskpal_sprite_id_t desired_grp = sprite_transition_group(desired_id);
    if (!s_trans.initialized) {
        s_trans.initialized = true;
        s_trans.active_id = desired_id;
        s_trans.active_group = desired_grp;
        s_trans.target_id = desired_id;
        s_trans.step = 0;
        s_trans.last_tick = tick10;
        return desired_id;
    }

    if (desired_grp != s_trans.active_group && s_trans.step == 0) {
        s_trans.target_id = desired_id;
        s_trans.step = 1;
        s_trans.last_tick = tick10;
    } else if (s_trans.step == 1) {
        s_trans.target_id = desired_id;
        if (tick10 != s_trans.last_tick) {
            s_trans.active_id = desired_id;
            s_trans.active_group = desired_grp;
            s_trans.step = 2;
            s_trans.last_tick = tick10;
        }
    } else if (s_trans.step == 2) {
        s_trans.active_id = desired_id;
        s_trans.active_group = desired_grp;
        if (tick10 != s_trans.last_tick) {
            s_trans.step = 3;
            s_trans.last_tick = tick10;
        }
    } else if (s_trans.step == 3) {
        s_trans.active_id = desired_id;
        s_trans.active_group = desired_grp;
        if (tick10 != s_trans.last_tick) {
            s_trans.step = 0;
            s_trans.last_tick = tick10;
        }
    } else {
        s_trans.active_id = desired_id;
        s_trans.active_group = desired_grp;
    }

    switch (s_trans.step) {
    case 1: *squash_x_pct = 107; *squash_y_pct = 93;  break; /* anticipate */
    case 2: *squash_x_pct = 95;  *squash_y_pct = 106; break; /* pop into new expression */
    case 3: *squash_x_pct = 102; *squash_y_pct = 98;  break; /* gentle settle */
    default: break;
    }
    return s_trans.active_id;
}

/* Resolve which overlay accessory sprite (if any) to wear. */
static deskpal_sprite_id_t resolve_accessory_sprite(const companion_state_t *state,
                                                    deskpal_sprite_id_t body_id)
{
    if (!state) return DESKPAL_SPRITE_COUNT;
    uint8_t mode = state->accessory;
    deskpal_sprite_id_t acc = DESKPAL_SPRITE_COUNT;
    if (mode == COMPANION_ACC_NONE) return DESKPAL_SPRITE_COUNT;
    if (mode == COMPANION_ACC_AUTO) {
        if (state->pet.bond >= COMPANION_PET_BOND_MAX) acc = DESKPAL_SPRITE_ACC_CROWN;
        else if (state->streak >= 7u) acc = DESKPAL_SPRITE_ACC_SHADES;
        else if (state->pet.stage == COMPANION_PET_STAGE_ADULT) {
            switch ((companion_pet_personality_t)state->pet.personality) {
            case COMPANION_PET_PERSONALITY_SCHOLAR:   acc = DESKPAL_SPRITE_ACC_GLASSES; break;
            case COMPANION_PET_PERSONALITY_FOODIE:    acc = DESKPAL_SPRITE_ACC_CHEF; break;
            case COMPANION_PET_PERSONALITY_NIGHT_OWL: acc = DESKPAL_SPRITE_ACC_NIGHTCAP; break;
            case COMPANION_PET_PERSONALITY_CUDDLY:    acc = DESKPAL_SPRITE_ACC_BOW; break;
            default: break;
            }
        }
    } else {
        switch ((companion_accessory_t)mode) {
        case COMPANION_ACC_GLASSES:  acc = DESKPAL_SPRITE_ACC_GLASSES; break;
        case COMPANION_ACC_CHEF:     acc = DESKPAL_SPRITE_ACC_CHEF; break;
        case COMPANION_ACC_NIGHTCAP: acc = DESKPAL_SPRITE_ACC_NIGHTCAP; break;
        case COMPANION_ACC_BOW:      acc = DESKPAL_SPRITE_ACC_BOW; break;
        case COMPANION_ACC_CROWN:    acc = DESKPAL_SPRITE_ACC_CROWN; break;
        case COMPANION_ACC_SHADES:   acc = DESKPAL_SPRITE_ACC_SHADES; break;
        default: break;
        }
    }
    if (acc == DESKPAL_SPRITE_COUNT) return DESKPAL_SPRITE_COUNT;
    /* Take off eyewear while sleeping or walking sideways so eyes/frames stay natural. */
    if ((acc == DESKPAL_SPRITE_ACC_GLASSES || acc == DESKPAL_SPRITE_ACC_SHADES) &&
        (state->phase == COMPANION_PHASE_STANDBY ||
         body_id == DESKPAL_SPRITE_SLEEP || body_id == DESKPAL_SPRITE_SLEEP_2 ||
         body_id == DESKPAL_SPRITE_WALK_LEFT || body_id == DESKPAL_SPRITE_WALK_RIGHT ||
         body_id == DESKPAL_SPRITE_PEEK)) {
        return DESKPAL_SPRITE_COUNT;
    }
    return acc;
}

/* Adult loop slots already hold deskpal-pet-adult-*. Child and teen use their own frames. */
static deskpal_sprite_id_t stage_loop_sprite(uint8_t stage, deskpal_sprite_id_t id)
{
    static const deskpal_sprite_id_t adult_ids[] = {
        DESKPAL_SPRITE_FOCUS, DESKPAL_SPRITE_FOCUS_BLINK,
        DESKPAL_SPRITE_HUNGRY, DESKPAL_SPRITE_HUNGRY_2,
        DESKPAL_SPRITE_SICK, DESKPAL_SPRITE_SICK_2,
        DESKPAL_SPRITE_GAZE,
        DESKPAL_SPRITE_WALK_LEFT, DESKPAL_SPRITE_WALK_RIGHT,
        DESKPAL_SPRITE_YAWN, DESKPAL_SPRITE_PEEK,
        DESKPAL_SPRITE_ENERGETIC, DESKPAL_SPRITE_ENERGETIC_2,
        DESKPAL_SPRITE_SLEEP, DESKPAL_SPRITE_SLEEP_2,
        DESKPAL_SPRITE_BORED, DESKPAL_SPRITE_BORED_2,
        DESKPAL_SPRITE_DIRTY, DESKPAL_SPRITE_DIRTY_2,
        DESKPAL_SPRITE_OVERFED, DESKPAL_SPRITE_OVERFED_2,
        DESKPAL_SPRITE_ACTION_FEED, DESKPAL_SPRITE_ACTION_FEED_2,
        DESKPAL_SPRITE_ACTION_MEDICINE, DESKPAL_SPRITE_ACTION_MEDICINE_2,
        DESKPAL_SPRITE_ACTION_PLAY, DESKPAL_SPRITE_ACTION_PLAY_2,
        DESKPAL_SPRITE_ACTION_CLEAN, DESKPAL_SPRITE_ACTION_CLEAN_2,
    };
    static const deskpal_sprite_id_t child_ids[] = {
        DESKPAL_SPRITE_CHILD_FOCUS, DESKPAL_SPRITE_CHILD_FOCUS_BLINK,
        DESKPAL_SPRITE_CHILD_HUNGRY, DESKPAL_SPRITE_CHILD_HUNGRY_2,
        DESKPAL_SPRITE_CHILD_SICK, DESKPAL_SPRITE_CHILD_SICK_2,
        DESKPAL_SPRITE_CHILD_GAZE,
        DESKPAL_SPRITE_CHILD_WALK_LEFT, DESKPAL_SPRITE_CHILD_WALK_RIGHT,
        DESKPAL_SPRITE_CHILD_YAWN, DESKPAL_SPRITE_CHILD_PEEK,
        DESKPAL_SPRITE_CHILD_ENERGETIC, DESKPAL_SPRITE_CHILD_ENERGETIC_2,
        DESKPAL_SPRITE_CHILD_SLEEP_FACE, DESKPAL_SPRITE_CHILD_SLEEP_FACE_2,
        DESKPAL_SPRITE_CHILD_BORED, DESKPAL_SPRITE_CHILD_BORED_2,
        DESKPAL_SPRITE_CHILD_DIRTY, DESKPAL_SPRITE_CHILD_DIRTY_2,
        DESKPAL_SPRITE_CHILD_OVERFED, DESKPAL_SPRITE_CHILD_OVERFED_2,
        DESKPAL_SPRITE_CHILD_ACTION_FEED, DESKPAL_SPRITE_CHILD_ACTION_FEED_2,
        DESKPAL_SPRITE_CHILD_ACTION_MEDICINE, DESKPAL_SPRITE_CHILD_ACTION_MEDICINE_2,
        DESKPAL_SPRITE_CHILD_ACTION_PLAY, DESKPAL_SPRITE_CHILD_ACTION_PLAY_2,
        DESKPAL_SPRITE_CHILD_ACTION_CLEAN, DESKPAL_SPRITE_CHILD_ACTION_CLEAN_2,
    };
    static const deskpal_sprite_id_t teen_ids[] = {
        DESKPAL_SPRITE_TEEN_FOCUS, DESKPAL_SPRITE_TEEN_FOCUS_BLINK,
        DESKPAL_SPRITE_TEEN_HUNGRY, DESKPAL_SPRITE_TEEN_HUNGRY_2,
        DESKPAL_SPRITE_TEEN_SICK, DESKPAL_SPRITE_TEEN_SICK_2,
        DESKPAL_SPRITE_TEEN_GAZE,
        DESKPAL_SPRITE_TEEN_WALK_LEFT, DESKPAL_SPRITE_TEEN_WALK_RIGHT,
        DESKPAL_SPRITE_TEEN_YAWN, DESKPAL_SPRITE_TEEN_PEEK,
        DESKPAL_SPRITE_TEEN_ENERGETIC, DESKPAL_SPRITE_TEEN_ENERGETIC_2,
        DESKPAL_SPRITE_TEEN_SLEEP_FACE, DESKPAL_SPRITE_TEEN_SLEEP_FACE_2,
        DESKPAL_SPRITE_TEEN_BORED, DESKPAL_SPRITE_TEEN_BORED_2,
        DESKPAL_SPRITE_TEEN_DIRTY, DESKPAL_SPRITE_TEEN_DIRTY_2,
        DESKPAL_SPRITE_TEEN_OVERFED, DESKPAL_SPRITE_TEEN_OVERFED_2,
        DESKPAL_SPRITE_TEEN_ACTION_FEED, DESKPAL_SPRITE_TEEN_ACTION_FEED_2,
        DESKPAL_SPRITE_TEEN_ACTION_MEDICINE, DESKPAL_SPRITE_TEEN_ACTION_MEDICINE_2,
        DESKPAL_SPRITE_TEEN_ACTION_PLAY, DESKPAL_SPRITE_TEEN_ACTION_PLAY_2,
        DESKPAL_SPRITE_TEEN_ACTION_CLEAN, DESKPAL_SPRITE_TEEN_ACTION_CLEAN_2,
    };
    const deskpal_sprite_id_t *table = NULL;
    if (stage == COMPANION_PET_STAGE_CHILD) table = child_ids;
    else if (stage == COMPANION_PET_STAGE_TEEN) table = teen_ids;
    else if (stage == COMPANION_PET_STAGE_BABY) {
        for (size_t i = 0; i < sizeof(adult_ids) / sizeof(adult_ids[0]); i++) {
            if (adult_ids[i] != id) continue;
            if (id == DESKPAL_SPRITE_FOCUS_BLINK || id == DESKPAL_SPRITE_HUNGRY_2 ||
                id == DESKPAL_SPRITE_SICK_2 || id == DESKPAL_SPRITE_SLEEP ||
                id == DESKPAL_SPRITE_SLEEP_2)
                return DESKPAL_SPRITE_BABY_BLINK;
            return DESKPAL_SPRITE_BABY;
        }
        return id;
    }
    if (!table) return id;
    for (size_t i = 0; i < sizeof(adult_ids) / sizeof(adult_ids[0]); i++) {
        if (adult_ids[i] == id) return table[i];
    }
    return id;
}

deskpal_sprite_id_t companion_ui_successful_action_sprite(uint8_t stage,
                                                         companion_pet_action_t action,
                                                         uint32_t tick10)
{
    bool frame2 = ((tick10 / 3u) & 1u) != 0u;
    return stage_loop_sprite(stage, pet_action_sprite(action, frame2));
}

static bool is_yearring_loop(deskpal_sprite_id_t id)
{
    if (id >= DESKPAL_SPRITE_CHILD_FOCUS && id < DESKPAL_SPRITE_COUNT) return true;
    switch (id) {
    case DESKPAL_SPRITE_FOCUS:
    case DESKPAL_SPRITE_FOCUS_BLINK:
    case DESKPAL_SPRITE_HUNGRY:
    case DESKPAL_SPRITE_HUNGRY_2:
    case DESKPAL_SPRITE_SICK:
    case DESKPAL_SPRITE_SICK_2:
    case DESKPAL_SPRITE_GAZE:
    case DESKPAL_SPRITE_WALK_LEFT:
    case DESKPAL_SPRITE_WALK_RIGHT:
    case DESKPAL_SPRITE_YAWN:
    case DESKPAL_SPRITE_PEEK:
    case DESKPAL_SPRITE_ENERGETIC:
    case DESKPAL_SPRITE_ENERGETIC_2:
    case DESKPAL_SPRITE_SLEEP:
    case DESKPAL_SPRITE_SLEEP_2:
    case DESKPAL_SPRITE_BORED:
    case DESKPAL_SPRITE_BORED_2:
    case DESKPAL_SPRITE_DIRTY:
    case DESKPAL_SPRITE_DIRTY_2:
    case DESKPAL_SPRITE_OVERFED:
    case DESKPAL_SPRITE_OVERFED_2:
    case DESKPAL_SPRITE_ACTION_FEED:
    case DESKPAL_SPRITE_ACTION_FEED_2:
    case DESKPAL_SPRITE_ACTION_MEDICINE:
    case DESKPAL_SPRITE_ACTION_MEDICINE_2:
    case DESKPAL_SPRITE_ACTION_PLAY:
    case DESKPAL_SPRITE_ACTION_PLAY_2:
    case DESKPAL_SPRITE_ACTION_CLEAN:
    case DESKPAL_SPRITE_ACTION_CLEAN_2:
        return true;
    default:
        return false;
    }
}

static void draw_character(const companion_state_t *state, uint32_t tick10,
                           const companion_behavior_view_t *behavior)
{
    if (!state) return;
    /*
     * Priority:
     * 1. LEVEL_UP notice -> new growth-stage body
     * 2. Active overfed action -> overfed expression
     * 3. Active care action -> action sprite
     * 4. Night standby -> sleeping face
     * 5. Energetic bonus / goal-met notice -> joyful energetic expression
     * 6. Dirty sickness or low hygiene -> dirty expression
     * 7. Other sickness -> sick expression
     * 8. Hunger -> hungry expression
     * 9. Low mood in companion/break -> bored/lonely expression
     * 10. Companion/break default -> current growth-stage body
     * 11. Focus -> current growth-stage body (full grown appearance), with focus HUD
     */
    /* Natural autonomous blink (~every 3.6s, occasional double-blink) & 2-frame action loops. */
    uint32_t bm = tick10 % 38u;
    bool blink = (bm == 0u || bm == 1u) || ((tick10 / 38u) % 3u == 0u && (bm == 5u || bm == 6u));
    bool action_f2 = ((tick10 / 3u) & 1u) != 0u; /* ~300ms per frame */
    bool mood_f2   = ((tick10 / 7u) & 1u) != 0u; /* ~700ms expressive loop */
    bool sleep_f2  = ((tick10 / 12u) & 1u) != 0u; /* ~1.2s gentle snore loop */

    deskpal_sprite_id_t id = phase_sprite(state->phase);
    bool is_baby = (state->pet.stage == COMPANION_PET_STAGE_BABY);
    if (is_baby) {
        /* Potted orange baby, including focus, hungry, and sick. */
        if (state->phase == COMPANION_PHASE_FOCUS) {
            id = blink ? DESKPAL_SPRITE_BABY_BLINK : DESKPAL_SPRITE_BABY;
        } else if (state->phase == COMPANION_PHASE_STANDBY) {
            id = DESKPAL_SPRITE_BABY_BLINK;
        } else if (state->pet_action_seconds > 0 &&
                   state->pet_action_result == COMPANION_PET_ACTION_OK) {
            id = (state->pet_action == COMPANION_PET_ACTION_CLEAN)
                     ? DESKPAL_SPRITE_BABY_BLINK
                     : (action_f2 ? DESKPAL_SPRITE_BABY_HAPPY2 : DESKPAL_SPRITE_BABY_CURIOUS);
        } else if (state->notice_seconds > 0 &&
                   (state->notice == COMPANION_NOTICE_BOND_UP ||
                    state->notice == COMPANION_NOTICE_REUNION ||
                    state->notice == COMPANION_NOTICE_GOAL_MET ||
                    state->notice == COMPANION_NOTICE_CURED ||
                    state->notice == COMPANION_NOTICE_FOCUS_WARMTH ||
                    state->notice == COMPANION_NOTICE_FOCUS_BONUS)) {
            id = action_f2 ? DESKPAL_SPRITE_BABY_HAPPY2 : DESKPAL_SPRITE_BABY;
        } else if (state->lonely || state->vitality != COMPANION_VITALITY_FULL) {
            id = mood_f2 ? DESKPAL_SPRITE_BABY_CURIOUS : DESKPAL_SPRITE_BABY;
        } else {
            id = blink ? DESKPAL_SPRITE_BABY_BLINK : DESKPAL_SPRITE_BABY;
        }
    } else if (state->notice_seconds > 0 && state->notice == COMPANION_NOTICE_LEVEL_UP) {
        id = stage_sprite(state->pet.stage, blink);
    } else if (state->pet_action_seconds > 0 &&
               state->pet_action_result == COMPANION_PET_ACTION_OVERFED) {
        id = action_f2 ? DESKPAL_SPRITE_OVERFED_2 : DESKPAL_SPRITE_OVERFED;
    } else if (state->pet_action_seconds > 0 &&
               state->pet_action_result == COMPANION_PET_ACTION_OK) {
        id = companion_ui_successful_action_sprite(state->pet.stage,
                                                   state->pet_action, tick10);
    } else if (state->phase == COMPANION_PHASE_STANDBY) {
        id = sleep_f2 ? DESKPAL_SPRITE_SLEEP_2 : DESKPAL_SPRITE_SLEEP;
    } else if (state->notice_seconds > 0 &&
               (state->notice == COMPANION_NOTICE_FOCUS_BONUS ||
                state->notice == COMPANION_NOTICE_FOCUS_WARMTH ||
                state->notice == COMPANION_NOTICE_CURED ||
                state->notice == COMPANION_NOTICE_BOND_UP ||
                state->notice == COMPANION_NOTICE_REUNION ||
                state->notice == COMPANION_NOTICE_GOAL_MET)) {
        id = action_f2 ? DESKPAL_SPRITE_ENERGETIC_2 : DESKPAL_SPRITE_ENERGETIC;
    } else if (state->pet.sick &&
               state->pet.sick_reason == COMPANION_PET_SICK_DIRT) {
        id = mood_f2 ? DESKPAL_SPRITE_DIRTY_2 : DESKPAL_SPRITE_DIRTY;
    } else if (state->vitality == COMPANION_VITALITY_SICK) {
        id = mood_f2 ? DESKPAL_SPRITE_SICK_2 : DESKPAL_SPRITE_SICK;
    } else if (state->vitality == COMPANION_VITALITY_HUNGRY) {
        id = mood_f2 ? DESKPAL_SPRITE_HUNGRY_2 : DESKPAL_SPRITE_HUNGRY;
    } else if ((state->phase == COMPANION_PHASE_COMPANION ||
                state->phase == COMPANION_PHASE_BREAK) &&
               state->pet.hygiene < 20) {
        id = mood_f2 ? DESKPAL_SPRITE_DIRTY_2 : DESKPAL_SPRITE_DIRTY;
    } else if ((state->phase == COMPANION_PHASE_COMPANION ||
                state->phase == COMPANION_PHASE_BREAK) &&
               (state->lonely || state->pet.mood < 45)) {
        id = mood_f2 ? DESKPAL_SPRITE_BORED_2 : DESKPAL_SPRITE_BORED;
    } else if (state->phase == COMPANION_PHASE_BREAK ||
               state->phase == COMPANION_PHASE_COMPANION ||
               state->phase == COMPANION_PHASE_CELEBRATE) {
        /* Celebrate stays on the stage year-ring. deskpal-char-complete is not selected. */
        id = stage_sprite(state->pet.stage, blink);
    } else if (state->phase == COMPANION_PHASE_FOCUS) {
        /* Keep the full grown body in focus so the avatar always matches the
         * current growth stage; the countdown, progress bar and spark carry
         * the focus context instead of a separate squint frame. */
        id = stage_sprite(state->pet.stage, blink);
    }

    /* Procedural living motion (10 FPS, zero extra flash). */
    int dx = 0;
    int dy = 0;
    if (state->phase == COMPANION_PHASE_STANDBY) {
        static const int sleep_bob[24] = {
            0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1,
            0, 0, 0, -1, -1, -1, -1, -1, -1, -1, -1, -1
        };
        dy = sleep_bob[tick10 % 24u];
    } else if (is_joyful_state(state)) {
        static const int hop[8] = {0, -3, -5, -4, -1, 0, 0, 0};
        dy = hop[tick10 % 8u];
    } else if (is_rejected_action(state)) {
        /* Gentle polite head-shake when an action is on cooldown or unavailable. */
        static const int shake[6] = {-2, 2, -2, 2, 0, 0};
        dx = shake[tick10 % 6u];
    } else if (is_shiver_state(state)) {
        uint32_t m = tick10 % 20u;
        if (m == 0u || m == 2u) dx = -2;
        else if (m == 1u || m == 3u) dx = 2;
    } else {
        static const int breathe[16] = {
            0, 0, -1, -2, -2, -2, -1, 0,
            0, 0, 1, 2, 2, 2, 1, 0
        };
        dy = breathe[tick10 % 16u];
    }

    bool extra_sparkles = false;
    bool show_hearts = false;
    bool show_yawn = false;
    bool show_personality_prop = false;
    int vig_zoom = 100;
    uint32_t vig_elapsed = 0;
    update_idle_vignette(state, tick10, behavior, &dx, &dy, &vig_zoom, &id,
                         &extra_sparkles, &show_hearts, &show_yawn,
                         &show_personality_prop, &vig_elapsed);

    /* Smooth squash-and-stretch transition between expression groups. */
    int squash_x = 100;
    int squash_y = 100;
    id = step_sprite_transition(id, tick10, &squash_x, &squash_y);

    /* Subtle bouncy jelly elasticity only on joyful vertical hops (not sideways stroll/gaze). */
    bool sideways_motion = (id == DESKPAL_SPRITE_WALK_LEFT ||
                            id == DESKPAL_SPRITE_WALK_RIGHT ||
                            id == DESKPAL_SPRITE_PEEK ||
                            id == DESKPAL_SPRITE_GAZE ||
                            state->pet.stage == COMPANION_PET_STAGE_BABY);
    if (!sideways_motion) {
        if (dy <= -4) {
            squash_x = (squash_x * 97 + 50) / 100;
            squash_y = (squash_y * 104 + 50) / 100;
        } else if (dy >= 2) {
            squash_x = (squash_x * 102 + 50) / 100;
            squash_y = (squash_y * 98 + 50) / 100;
        }
    }

    deskpal_sprite_id_t draw_id = stage_loop_sprite(state->pet.stage, id);
    int st_pct = stage_scale_pct(state->pet.stage);
    int base_scale = (is_stage_native_sprite(draw_id) || is_yearring_loop(draw_id)) ? 100 : st_pct;
    int final_sx = (base_scale * squash_x * vig_zoom + 5000) / 10000;
    int final_sy = (base_scale * squash_y * vig_zoom + 5000) / 10000;

    /* Dynamic ground shadow: scaled to growth stage, narrows on jump, widens on landing. */
    uint16_t shadow_col = companion_shadow_color(state);
    int base_rx = (28 * st_pct + 50) / 100;
    int srx = base_rx + dy * 2;
    if (srx < 12) srx = 12;
    if (srx > 34) srx = 34;
    int sry = dy < -2 ? 3 : 4;
    if (state->phase == COMPANION_PHASE_FOCUS || state->phase == COMPANION_PHASE_CELEBRATE) {
        lcd_fill_ellipse(DESKPAL_CHAR_X + DESKPAL_CHAR_W / 2 + dx,
                         DESKPAL_CHAR_Y + DESKPAL_CHAR_H - 3,
                         srx, sry, shadow_col);
    }

    const uint8_t *sprite = deskpal_sprite_data(draw_id);
    const uint16_t *palette = deskpal_sprite_palette(draw_id);
    int pal_len = deskpal_sprite_palette_len(draw_id);
    if (!sprite || !palette) return;
    int anchor_cx = DESKPAL_CHAR_X + DESKPAL_CHAR_W / 2 + dx;
    int anchor_by = DESKPAL_CHAR_Y + DESKPAL_CHAR_H + dy + 3;

    /* Evolution ceremony: pulsing golden halo behind the pet! */
    if (state->notice_seconds > 0 && state->notice == COMPANION_NOTICE_LEVEL_UP) {
        int hr = 48 + (int)((tick10 * 3u) % 14u);
        uint16_t halo = ((tick10 / 2u) & 1u) ? lcd_rgb(245, 208, 127) : lcd_rgb(255, 236, 214);
        lcd_draw_arc(anchor_cx, DESKPAL_CHAR_Y + 68 + dy, hr, 0, 359, halo);
    }

    if (is_baby_potted_sprite(draw_id)) {
        blit_baby_potted_sprite(DESKPAL_CHAR_X, DESKPAL_CHAR_Y + 3,
                                dx, dy, sprite, palette, pal_len);
    } else {
        lcd_blit_indexed_scaled(anchor_cx, anchor_by,
                                DESKPAL_CHAR_W, DESKPAL_CHAR_H,
                                final_sx, final_sy,
                                sprite, palette, pal_len,
                                DESKPAL_TRANSPARENT_INDEX);
    }

    /* Rainy day lotus leaf umbrella for outdoor stages (CHILD+); BABY stays cozy indoors. */
    bool rain_umbrella = (state->phase == COMPANION_PHASE_COMPANION &&
                          state->weather == COMPANION_WEATHER_RAIN &&
                          state->pet.stage >= COMPANION_PET_STAGE_CHILD &&
                          id != DESKPAL_SPRITE_GAZE &&
                          id != DESKPAL_SPRITE_SLEEP &&
                          id != DESKPAL_SPRITE_SLEEP_2);
    deskpal_sprite_id_t acc_id = DESKPAL_SPRITE_COUNT;
    if (rain_umbrella) {
        acc_id = DESKPAL_SPRITE_ACC_UMBRELLA;
    } else if (state->pet.stage != COMPANION_PET_STAGE_BABY) {
        acc_id = resolve_accessory_sprite(state, id);
    }
    if (acc_id != DESKPAL_SPRITE_COUNT) {
        const uint8_t *acc_sprite = deskpal_sprite_data(acc_id);
        const uint16_t *acc_pal = deskpal_sprite_palette(acc_id);
        int acc_pal_len = deskpal_sprite_palette_len(acc_id);
        if (acc_sprite && acc_pal) {
            int acc_sx = (st_pct * squash_x * vig_zoom + 5000) / 10000;
            int acc_sy = (st_pct * squash_y * vig_zoom + 5000) / 10000;
            int acc_lean = 0;
            if (id == DESKPAL_SPRITE_WALK_LEFT || id == DESKPAL_SPRITE_PEEK) acc_lean = -3;
            else if (id == DESKPAL_SPRITE_WALK_RIGHT) acc_lean = 3;
            lcd_blit_indexed_scaled(anchor_cx + acc_lean, anchor_by,
                                    DESKPAL_CHAR_W, DESKPAL_CHAR_H,
                                    acc_sx, acc_sy,
                                    acc_sprite, acc_pal, acc_pal_len,
                                    DESKPAL_TRANSPARENT_INDEX);
        }
    }

    if (state->phase == COMPANION_PHASE_CELEBRATE ||
        (state->notice_seconds > 0 && state->notice == COMPANION_NOTICE_LEVEL_UP)) {
        draw_confetti(tick10);
    }
    if (is_joyful_state(state) || extra_sparkles ||
        (state->phase == COMPANION_PHASE_COMPANION && companion_pet_is_golden(&state->pet))) {
        draw_ambient_sparkles(tick10);
    }
    if (show_hearts ||
        (state->notice_seconds > 0 &&
         (state->notice == COMPANION_NOTICE_BOND_UP ||
          state->notice == COMPANION_NOTICE_REUNION))) {
        draw_floating_hearts(120 + dx, DESKPAL_CHAR_Y + 6, vig_elapsed ? vig_elapsed : tick10);
    }
    if (show_yawn) {
        draw_yawn_bubble(120 + dx, DESKPAL_CHAR_Y + 12, vig_elapsed);
    }
    if (show_personality_prop) {
        draw_personality_prop(state->pet.personality, 120 + dx, DESKPAL_CHAR_Y, vig_elapsed);
    }
    draw_care_vfx(state, 120 + dx, DESKPAL_CHAR_Y, tick10);

    /* Focus mode subtle occasional inspiration spark (~every 20s for 2.2s). */
    if (state->phase == COMPANION_PHASE_FOCUS && (tick10 % 200u) < 22u) {
        uint32_t ph = tick10 % 200u;
        int sx = 158;
        int sy = DESKPAL_CHAR_Y + 18 - (int)(ph / 4u);
        uint16_t sp = lcd_rgb(245, 208, 127);
        lcd_fill_rect(sx - 3, sy, 7, 1, sp);
        lcd_fill_rect(sx, sy - 3, 1, 7, sp);
    }
}

/*
 * The pill badge means "medicine can cure this sickness". Dirt sickness is
 * cleaned instead, and starvation needs feeding first; showing a pill there
 * would suggest the wrong action. No badge without stock or without a clock.
 */
static bool medicine_can_cure(const companion_state_t *state)
{
    if (!state->time_valid || !state->pet.sick || state->pet.medicine == 0) return false;
    switch ((companion_pet_sick_reason_t)state->pet.sick_reason) {
    case COMPANION_PET_SICK_OVERFEED:
    case COMPANION_PET_SICK_FATIGUE:
        return true;
    case COMPANION_PET_SICK_STARVATION:
        return state->pet.satiety > 0;
    case COMPANION_PET_SICK_DIRT:
    default:
        return false;
    }
}

/* One badge at a time. Medicine-curable sickness outranks plain hunger. */
static bool hunger_badge_needed(const companion_state_t *state)
{
    if (!state->time_valid) return false;
    if (state->pet.satiety < 30) return true;
    return state->pet.sick &&
           state->pet.sick_reason == COMPANION_PET_SICK_STARVATION;
}

static bool dirty_badge_needed(const companion_state_t *state)
{
    if (!state->time_valid) return false;
    if (state->pet.hygiene < 20) return true;
    return state->pet.sick && state->pet.sick_reason == COMPANION_PET_SICK_DIRT;
}

static bool lonely_badge_needed(const companion_state_t *state)
{
    if (!state->time_valid) return false;
    return (state->phase == COMPANION_PHASE_COMPANION ||
            state->phase == COMPANION_PHASE_BREAK) &&
           (state->lonely || state->pet.mood < 45);
}

static void draw_status_badge(const companion_state_t *state, uint32_t tick10)
{
    const uint16_t *pal = deskpal_badge_palette();
    if (!pal) return;

    /* Night standby: calm Zzz floating gently upward. */
    if (state->phase == COMPANION_PHASE_STANDBY) {
        const uint8_t *zzz = deskpal_badge_data(DESKPAL_BADGE_SLEEP_ZZZ);
        if (!zzz) return;
        int z_dy = -((int)((tick10 / 4u) % 5u));
        lcd_blit_indexed(DESKPAL_SLEEP_X, DESKPAL_SLEEP_Y + z_dy,
                         DESKPAL_SLEEP_SIZE, DESKPAL_SLEEP_SIZE,
                         zzz, pal,
                         DESKPAL_PALETTE_LEN, DESKPAL_TRANSPARENT_INDEX);
        return;
    }
    uint32_t phase = (uint32_t)(esp_timer_get_time() / 1000 / DESKPAL_PILL_BLINK_MS);
    if (phase & 1u) return; /* 1 Hz blink: 500 ms on, 500 ms off */

    static const int badge_bob[8] = {0, -1, -2, -1, 0, 1, 2, 1};
    int bdy = badge_bob[tick10 % 8u];

    deskpal_badge_id_t bid = DESKPAL_BADGE_COUNT;
    if (medicine_can_cure(state)) {
        bid = DESKPAL_BADGE_SICK_PILL;
    } else if (state->pet_action_seconds > 0 &&
               state->pet_action_result == COMPANION_PET_ACTION_OVERFED) {
        bid = DESKPAL_BADGE_OVERFEED_WARN;
    } else if (hunger_badge_needed(state)) {
        bid = DESKPAL_BADGE_HUNGRY_RICE;
    } else if (dirty_badge_needed(state)) {
        bid = DESKPAL_BADGE_DIRTY_SOAP;
    } else if (lonely_badge_needed(state)) {
        bid = DESKPAL_BADGE_LONELY_HEART;
    }
    if (bid == DESKPAL_BADGE_COUNT) return;
    const uint8_t *icon = deskpal_badge_data(bid);
    if (!icon) return;
    lcd_blit_indexed(DESKPAL_PILL_X, DESKPAL_PILL_Y + bdy,
                     DESKPAL_PILL_SIZE, DESKPAL_PILL_SIZE,
                     icon, pal,
                     DESKPAL_PALETTE_LEN, DESKPAL_TRANSPARENT_INDEX);
}

static void draw_online_dot(bool online)
{
    uint16_t color = online ? DESKPAL_DOT_ONLINE : lcd_rgb(72, 88, 112);
    lcd_fill_ellipse(DESKPAL_DOT_CX, DESKPAL_DOT_CY, DESKPAL_DOT_R, DESKPAL_DOT_R, color);
}

static const char *notice_label(const companion_state_t *state)
{
    if (state->notice_seconds == 0) return NULL;
    switch (state->notice) {
    case COMPANION_NOTICE_REUNION:         return companion_pet_is_golden(&state->pet)
                                                   ? "WELCOME HOME" : "MISSED YOU!";
    case COMPANION_NOTICE_FOCUS_REWARD:    return "+20XP +1FOOD";
    case COMPANION_NOTICE_FOCUS_WARMTH:    return "WARM LIGHT!";
    case COMPANION_NOTICE_FOCUS_BONUS:     return "+25XP BONUS!";
    case COMPANION_NOTICE_MEDICINE_REWARD: return "+1 MEDICINE";
    case COMPANION_NOTICE_BOND_UP:         return "BOND UP!";
    case COMPANION_NOTICE_CURED:           return "CURED!";
    case COMPANION_NOTICE_GOAL_MET:        return "GOAL MET!";
    case COMPANION_NOTICE_LEVEL_UP:        return "EVOLVED!";
    default:                               return NULL;
    }
}

static const char *behavior_event_label(uint8_t event)
{
    switch ((companion_behavior_event_t)event) {
    case COMPANION_BEHAVIOR_EVENT_REST_SOON:    return "REST SOON";
    case COMPANION_BEHAVIOR_EVENT_FOR_YOU:      return "FOR YOU!";
    case COMPANION_BEHAVIOR_EVENT_WELCOME_HOME: return "WELCOME HOME";
    default:                                    return NULL;
    }
}

/* Window-world director event, shown in the same transient text slot. */
static const char *director_event_label(companion_behavior_t *behavior, uint32_t now_ms)
{
    if (!behavior) return NULL;
    uint8_t active = companion_director_active(&behavior->director, now_ms);
    if (active == COMPANION_EVENT_NONE) return NULL;
    return companion_director_event_label(active);
}

/* Tiny 9x8 pixel emblem drawn next to ADULT stage label to show locked-in personality. */
static void draw_personality_emblem(uint8_t personality)
{
    static const char *const k_glasses[7] = {
        ".........",
        ".ooo.ooo.",
        "o..ooo..o",
        "o..o.o..o",
        ".oo...oo.",
        ".........",
        ".........",
    };
    static const char *const k_onigiri[7] = {
        "...ooo...",
        "..oWWWo..",
        ".oWWWWWo.",
        "oWWoooWWo",
        "oWWoooWWo",
        ".ooooooo.",
        ".........",
    };
    static const char *const k_moon[7] = {
        "..oooo...",
        ".oGGoo...",
        "oGGo.....",
        "oGGo.....",
        ".oGGoo...",
        "..oooo...",
        ".........",
    };

    int x0 = 148;
    int y0 = DESKPAL_STAGE_CY - 4;
    if (personality == COMPANION_PET_PERSONALITY_CUDDLY) {
        draw_bond_heart(x0, y0, 2);
        return;
    }

    const char *const *grid = NULL;
    if (personality == COMPANION_PET_PERSONALITY_SCHOLAR) grid = k_glasses;
    else if (personality == COMPANION_PET_PERSONALITY_FOODIE) grid = k_onigiri;
    else if (personality == COMPANION_PET_PERSONALITY_NIGHT_OWL) grid = k_moon;
    if (!grid) return;

    uint16_t outline = lcd_rgb(49, 23, 5);
    uint16_t gold    = lcd_rgb(245, 208, 127);
    uint16_t cream   = lcd_rgb(255, 236, 214);
    for (int y = 0; y < 7; y++) {
        for (int x = 0; x < 9; x++) {
            char c = grid[y][x];
            if (c == '.') continue;
            uint16_t col = (c == 'G') ? gold : (c == 'W' ? cream : outline);
            lcd_set_pixel(x0 + x, y0 + y, col);
        }
    }
}

static const char *pet_action_label(const companion_state_t *state)
{
    switch (state->pet_action_result) {
    case COMPANION_PET_ACTION_OVERFED:     return "FULL NOW";
    case COMPANION_PET_ACTION_COOLDOWN:
        if (state->pet_action == COMPANION_PET_ACTION_FEED)  return "FULL NOW";
        if (state->pet_action == COMPANION_PET_ACTION_CLEAN) return "SO CLEAN";
        return "RESTING";
    case COMPANION_PET_ACTION_NO_FOOD:     return "NO FRUIT";
    case COMPANION_PET_ACTION_NO_MEDICINE: return "NO CANDY";
    case COMPANION_PET_ACTION_NOT_SICK:    return "FEEL GOOD";
    case COMPANION_PET_ACTION_TOO_SICK:    return "NEEDS REST";
    default: break;
    }
    /*
     * Interaction rhythm by stage (GROWTH_COMPLEXITY_PLAN.md 3.2.1): the same
     * invitation, answered in each stage's own voice. Teen gets the deliberately
     * reluctant "FINE..YUM!" beat, adult answers warmly in its own register.
     */
    switch (state->pet_action) {
    case COMPANION_PET_ACTION_FEED:
        if (state->pet.stage == COMPANION_PET_STAGE_BABY)   return "DEW DROP!";
        if (state->pet.stage == COMPANION_PET_STAGE_TEEN)   return "FINE..YUM!";
        if (state->pet.stage == COMPANION_PET_STAGE_ADULT ||
            companion_pet_is_golden(&state->pet))           return "COZY!";
        return "YUM!";
    case COMPANION_PET_ACTION_MEDICINE: return "SOOTHED!";
    case COMPANION_PET_ACTION_PLAY:
        if (state->pet.stage == COMPANION_PET_STAGE_BABY)   return "WIGGLE!";
        if (state->pet.stage == COMPANION_PET_STAGE_TEEN)   return "OH, THANKS";
        return "PLAY!";
    case COMPANION_PET_ACTION_CLEAN: return "SPARKLE!";
    default: return "";
    }
}

static void draw_bond_heart(int x0, int y0, int fill_state)
{
    /* 9x8 pixel heart: 'o'=outline, 'L'=left half, 'H'=left highlight, 'R'=right half. */
    static const char *const k_heart[8] = {
        ".oo...oo.",
        "oHLo.oRRo",
        "oLLLoRRRo",
        "oLLLLRRRo",
        ".oLLLRRo.",
        "..oLLRo..",
        "...oLo...",
        "....o....",
    };
    uint16_t outline_on  = lcd_rgb(49, 23, 5);
    uint16_t outline_off = lcd_rgb(49, 23, 5);
    uint16_t fill_on     = lcd_rgb(255, 114, 102);
    uint16_t fill_hi     = lcd_rgb(255, 232, 200);
    uint16_t fill_off    = lcd_rgb(92, 132, 112);

    uint16_t outline = fill_state > 0 ? outline_on : outline_off;
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 9; x++) {
            char c = k_heart[y][x];
            if (c == '.') continue;
            uint16_t col;
            if (c == 'o') {
                col = outline;
            } else if (c == 'H') {
                col = fill_state >= 1 ? fill_hi : fill_off;
            } else if (c == 'L') {
                col = fill_state >= 1 ? fill_on : fill_off;
            } else { /* 'R' */
                col = fill_state >= 2 ? fill_on : fill_off;
            }
            lcd_set_pixel(x0 + x, y0 + y, col);
        }
    }
}

static void draw_bond_hearts(uint16_t bond, uint32_t tick10)
{
    static uint16_t s_prev_bond = 0;
    static bool s_prev_valid = false;
    static uint32_t s_bounce_until = 0;

    if (s_prev_valid && bond > s_prev_bond) {
        s_bounce_until = tick10 + 30u; /* 3 seconds gentle bounce on bond gain */
    }
    s_prev_bond = bond;
    s_prev_valid = true;

    /* 0..10 half-hearts: hidden when bond == 0; earned hearts appear one by one, centered. */
    int halves = 0;
    if (bond >= 900u) halves = 10;
    else if (bond > 0u) halves = 1 + (int)(bond / 100u);
    if (halves == 0) return;

    int count = (halves + 1) / 2; /* 1..5 hearts earned so far */
    int active_heart = count - 1;
    bool bouncing = (int32_t)(s_bounce_until - tick10) > 0;
    static const int hop[6] = {0, -2, -3, -2, 0, 0};

    /* Center only the earned hearts: 9px wide, 5px gap (stride 14px). */
    int total_w = count * 9 + (count - 1) * 5;
    int start_x = DESKPAL_TODAY_CX - total_w / 2;
    int base_y = DESKPAL_TODAY_CY - 3;
    for (int i = 0; i < count; i++) {
        int rem = halves - i * 2;
        int fill = rem >= 2 ? 2 : 1;
        int dy = (bouncing && i == active_heart) ? hop[tick10 % 6u] : 0;
        draw_bond_heart(start_x + i * 14, base_y + dy, fill);
    }
}

static bool is_focus_mode(companion_phase_t phase)
{
    return phase == COMPANION_PHASE_FOCUS ||
           phase == COMPANION_PHASE_CELEBRATE ||
           phase == COMPANION_PHASE_BREAK;
}

void companion_ui_init(void)
{
    companion_behavior_init(&s_behavior, 0x5eed1234u);
}

companion_behavior_t *companion_ui_behavior(void)
{
    return &s_behavior;
}

void companion_ui_render(const companion_state_t *state)
{
    if (!state) return;

    uint32_t tick10 = (uint32_t)(esp_timer_get_time() / 100000LL);
    uint32_t now_ms = tick10 * 100u;
    companion_behavior_tick(&s_behavior, state, now_ms);
    companion_behavior_view_t behavior = companion_behavior_view(&s_behavior, now_ms);
    draw_storybook_background(state);
    draw_companion_atmosphere(state, tick10);
    if (behavior.gift) {
        const uint8_t *px = deskpal_badge_data(DESKPAL_BADGE_PROP_DAISY);
        const uint16_t *pal = deskpal_badge_palette();
        if (px && pal) {
            lcd_blit_indexed(192, 142, DESKPAL_PILL_SIZE, DESKPAL_PILL_SIZE,
                             px, pal, DESKPAL_PALETTE_LEN, DESKPAL_TRANSPARENT_INDEX);
        }
    }
    draw_character(state, tick10, &behavior);
    draw_status_badge(state, tick10);

    uint16_t text = hud_text_color();
    char streak[8];
    companion_progress_format_streak(streak, sizeof(streak), state->streak);
    /* Left-aligned on the stage-label row. 8px glyph → top y = cy - 4. */
    draw_pixel_text(DESKPAL_STREAK_X, DESKPAL_STREAK_CY - DESKPAL_FONT_H / 2,
                    streak, 1, text);
    const char *stage_txt = companion_pet_is_golden(&state->pet)
                                ? "GOLD"
                                : companion_pet_stage_short_name((companion_pet_stage_t)state->pet.stage);
    draw_centered_pixel_text(DESKPAL_STAGE_CX, DESKPAL_STAGE_CY, stage_txt, 1, text);
    if (state->pet.stage == COMPANION_PET_STAGE_ADULT &&
        state->pet.personality != COMPANION_PET_PERSONALITY_NONE) {
        draw_personality_emblem(state->pet.personality);
    }

    /* Companion mode shows the live wall clock; focus mode shows the countdown; standby stays blank. */
    if (state->phase == COMPANION_PHASE_COMPANION) {
        const char *wall_clock = state->clock[0] ? state->clock : "--:--";
        draw_centered_pixel_text(DESKPAL_TIME_CX, DESKPAL_TIME_CY, wall_clock, 2, text);
    } else if (is_focus_mode(state->phase)) {
        char clock[16];
        snprintf(clock, sizeof(clock), "%02lu:%02lu",
                 (unsigned long)(state->remaining_seconds / 60u),
                 (unsigned long)(state->remaining_seconds % 60u));
        draw_centered_pixel_text(DESKPAL_TIME_CX, DESKPAL_TIME_CY, clock, 2, text);
        /* Subtle 120x3px focus progress bar right below countdown. */
        if (state->phase == COMPANION_PHASE_FOCUS && state->total_seconds > 0) {
            uint32_t elapsed = state->total_seconds > state->remaining_seconds
                                   ? (state->total_seconds - state->remaining_seconds)
                                   : 0u;
            int bar_w = 120;
            int fill_w = (int)((elapsed * (uint32_t)bar_w) / state->total_seconds);
            if (fill_w > bar_w) fill_w = bar_w;
            int bx = 120 - bar_w / 2;
            lcd_fill_rect(bx, 209, bar_w, 3, lcd_rgb(96, 52, 28));
            if (fill_w > 0) lcd_fill_rect(bx, 209, fill_w, 3, lcd_rgb(245, 208, 127));
        }
    }

    /* Transient feedback only (3s); persistent stat numbers are kept on the web page. */
    const char *notice = notice_label(state);
    if (notice) {
        draw_centered_pixel_text(DESKPAL_TIME_CX, 179, notice, 1, text);
    } else if (state->pet_action_seconds > 0) {
        draw_centered_pixel_text(DESKPAL_TIME_CX, 179, pet_action_label(state), 1, text);
    } else {
        const char *event = behavior_event_label(behavior.event);
        if (!event) event = director_event_label(&s_behavior, now_ms);
        if (event) draw_centered_pixel_text(DESKPAL_TIME_CX, 179, event, 1, text);
    }

    /* Bottom row: focus mode shows TODAY x/y; companion mode shows 5 pixel bond hearts. */
    if (is_focus_mode(state->phase)) {
        char today[24];
        companion_progress_format_today(today, sizeof(today),
                                        state->completed_sessions, state->daily_goal);
        draw_centered_pixel_text(DESKPAL_TODAY_CX, DESKPAL_TODAY_CY, today, 1, text);
    } else if (state->phase == COMPANION_PHASE_COMPANION) {
        draw_bond_hearts(state->pet.bond, tick10);
    }

    /* Offline only affects the network dot — never the character sprite. */
    draw_online_dot(state->online);
    lcd_flush();
}
