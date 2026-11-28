#include "asset_store.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "deskpal_sprites.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_spiffs.h"

#define TAG "assets"
#define ASSETS_BASE_PATH "/assets"
#define ASSETS_PAK_PATH  "/assets/deskpal.pak"

#define SPRITE_BYTES (DESKPAL_CHAR_W * DESKPAL_CHAR_H)
#define BADGE_BYTES  (DESKPAL_PILL_SIZE * DESKPAL_PILL_SIZE)

typedef struct __attribute__((packed)) {
    char magic[4];
    uint32_t version;
    uint32_t sprite_count;
    uint32_t badge_count;
} deskpal_pak_header_t;

static uint16_t s_timer_palette[DESKPAL_PALETTE_LEN];
static uint16_t s_vitality_palette[DESKPAL_PALETTE_LEN];
static uint8_t *s_sprites_buf;
static uint8_t *s_badges_buf;
static uint32_t s_sprite_count;
static uint32_t s_badge_count;

esp_err_t deskpal_assets_init(void)
{
    if (s_sprites_buf && s_badges_buf) return ESP_OK;

    esp_vfs_spiffs_conf_t conf = {
        .base_path = ASSETS_BASE_PATH,
        .partition_label = "assets",
        .max_files = 4,
        .format_if_mount_failed = false,
    };
    esp_err_t err = esp_vfs_spiffs_register(&conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "SPIFFS mount failed (%s)", esp_err_to_name(err));
        return err;
    }

    FILE *f = fopen(ASSETS_PAK_PATH, "rb");
    if (!f) {
        ESP_LOGE(TAG, "missing %s", ASSETS_PAK_PATH);
        return ESP_ERR_NOT_FOUND;
    }

    deskpal_pak_header_t hdr = {0};
    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) ||
        memcmp(hdr.magic, "DPK1", 4) != 0 || hdr.version != 1 ||
        hdr.sprite_count == 0 || hdr.sprite_count > 128 ||
        hdr.badge_count == 0 || hdr.badge_count > 64) {
        ESP_LOGE(TAG, "invalid deskpal.pak header");
        fclose(f);
        return ESP_ERR_INVALID_RESPONSE;
    }

    if (fread(s_timer_palette, sizeof(uint16_t), DESKPAL_PALETTE_LEN, f) != DESKPAL_PALETTE_LEN ||
        fread(s_vitality_palette, sizeof(uint16_t), DESKPAL_PALETTE_LEN, f) != DESKPAL_PALETTE_LEN) {
        ESP_LOGE(TAG, "failed reading palettes");
        fclose(f);
        return ESP_ERR_INVALID_SIZE;
    }

    size_t sprites_size = (size_t)hdr.sprite_count * SPRITE_BYTES;
    size_t badges_size = (size_t)hdr.badge_count * BADGE_BYTES;
    uint8_t *sp = (uint8_t *)heap_caps_malloc(sprites_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *bg = (uint8_t *)heap_caps_malloc(badges_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!sp || !bg) {
        ESP_LOGE(TAG, "PSRAM alloc failed (%u + %u bytes)",
                 (unsigned)sprites_size, (unsigned)badges_size);
        free(sp);
        free(bg);
        fclose(f);
        return ESP_ERR_NO_MEM;
    }

    bool ok = (fread(sp, 1, sprites_size, f) == sprites_size) &&
              (fread(bg, 1, badges_size, f) == badges_size);
    fclose(f);
    if (!ok) {
        ESP_LOGE(TAG, "truncated deskpal.pak");
        free(sp);
        free(bg);
        return ESP_ERR_INVALID_SIZE;
    }

    s_sprites_buf = sp;
    s_badges_buf = bg;
    s_sprite_count = hdr.sprite_count;
    s_badge_count = hdr.badge_count;
    ESP_LOGI(TAG, "loaded %lu sprites + %lu badges into PSRAM (%u KB)",
             (unsigned long)s_sprite_count, (unsigned long)s_badge_count,
             (unsigned)((sprites_size + badges_size) / 1024u));
    return ESP_OK;
}

const uint8_t *deskpal_sprite_data(deskpal_sprite_id_t id)
{
    if (!s_sprites_buf || s_sprite_count == 0) return NULL;
    uint32_t idx = (uint32_t)id;
    if (idx >= s_sprite_count) idx = 0;
    return s_sprites_buf + (size_t)idx * SPRITE_BYTES;
}

const uint16_t *deskpal_sprite_palette(deskpal_sprite_id_t id)
{
    switch (id) {
    case DESKPAL_SPRITE_HUNGRY:
    case DESKPAL_SPRITE_SICK:
    case DESKPAL_SPRITE_HUNGRY_2:
    case DESKPAL_SPRITE_SICK_2:
        return s_vitality_palette;
    default:
        return s_timer_palette;
    }
}

const uint8_t *deskpal_badge_data(deskpal_badge_id_t id)
{
    if (!s_badges_buf || s_badge_count == 0) return NULL;
    uint32_t idx = (uint32_t)id;
    if (idx >= s_badge_count) idx = 0;
    return s_badges_buf + (size_t)idx * BADGE_BYTES;
}

const uint16_t *deskpal_badge_palette(void)
{
    return s_timer_palette;
}
