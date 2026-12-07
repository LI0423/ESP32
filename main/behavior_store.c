#include "behavior_store.h"

#include <string.h>

#include "nvs.h"

#define BEHAVIOR_STORE_NAMESPACE "deskpal_beh"
#define BEHAVIOR_STORE_KEY "blob"
#define BEHAVIOR_STORE_VERSION 1u
#define BEHAVIOR_ENTRY_SIZE 6u
#define BEHAVIOR_ENTRY_COUNT 8u
#define BEHAVIOR_BLOB_SIZE (2u + 4u + BEHAVIOR_ENTRY_COUNT * BEHAVIOR_ENTRY_SIZE)

static void put_u32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)(value & 0xffu);
    out[1] = (uint8_t)((value >> 8) & 0xffu);
    out[2] = (uint8_t)((value >> 16) & 0xffu);
    out[3] = (uint8_t)((value >> 24) & 0xffu);
}

static uint32_t get_u32(const uint8_t *in)
{
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
           ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

esp_err_t behavior_store_save(const companion_behavior_t *behavior)
{
    if (!behavior) return ESP_ERR_INVALID_ARG;

    uint8_t blob[BEHAVIOR_BLOB_SIZE];
    memset(blob, 0, sizeof(blob));
    blob[0] = BEHAVIOR_STORE_VERSION;
    blob[1] = behavior->memory_head % BEHAVIOR_ENTRY_COUNT;
    put_u32(blob + 2, (uint32_t)behavior->memory_day);

    for (size_t i = 0; i < BEHAVIOR_ENTRY_COUNT; i++) {
        size_t offset = 6u + i * BEHAVIOR_ENTRY_SIZE;
        blob[offset] = behavior->memory[i].kind;
        blob[offset + 1] = behavior->memory[i].weight;
        put_u32(blob + offset + 2, (uint32_t)behavior->memory[i].day);
    }

    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(BEHAVIOR_STORE_NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(nvs, BEHAVIOR_STORE_KEY, blob, sizeof(blob));
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    return err;
}

esp_err_t behavior_store_load(companion_behavior_t *behavior)
{
    if (!behavior) return ESP_ERR_INVALID_ARG;

    uint8_t blob[BEHAVIOR_BLOB_SIZE];
    size_t length = sizeof(blob);
    nvs_handle_t nvs = 0;
    esp_err_t err = nvs_open(BEHAVIOR_STORE_NAMESPACE, NVS_READONLY, &nvs);
    if (err != ESP_OK) return err;
    err = nvs_get_blob(nvs, BEHAVIOR_STORE_KEY, blob, &length);
    nvs_close(nvs);
    if (err != ESP_OK) return err;
    if (length != sizeof(blob) || blob[0] != BEHAVIOR_STORE_VERSION)
        return ESP_ERR_INVALID_STATE;

    behavior->memory_head = blob[1] % BEHAVIOR_ENTRY_COUNT;
    behavior->memory_day = (int32_t)get_u32(blob + 2);
    for (size_t i = 0; i < BEHAVIOR_ENTRY_COUNT; i++) {
        size_t offset = 6u + i * BEHAVIOR_ENTRY_SIZE;
        uint8_t kind = blob[offset];
        uint8_t weight = blob[offset + 1];
        if (kind >= COMPANION_MEMORY_COUNT || weight > 100u) {
            kind = COMPANION_MEMORY_NONE;
            weight = 0u;
        }
        behavior->memory[i].kind = kind;
        behavior->memory[i].weight = weight;
        behavior->memory[i].day = (int32_t)get_u32(blob + offset + 2);
    }
    behavior->memory_revision++;
    return ESP_OK;
}
