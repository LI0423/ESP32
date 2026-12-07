#pragma once

#include "companion_behavior.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Persist the 8-slot behavior memory in its own NVS namespace. This does not
 * touch the pet wire schema or the existing config/timer keys. */
esp_err_t behavior_store_load(companion_behavior_t *behavior);
esp_err_t behavior_store_save(const companion_behavior_t *behavior);

#ifdef __cplusplus
}
#endif
