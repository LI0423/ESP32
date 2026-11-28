#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Mount the 6MB SPIFFS 'assets' partition and load deskpal.pak into PSRAM. */
esp_err_t deskpal_assets_init(void);

#ifdef __cplusplus
}
#endif
