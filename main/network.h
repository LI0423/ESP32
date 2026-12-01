#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "config_store.h"

#ifdef __cplusplus
extern "C" {
#endif

void companion_network_init(void);
void companion_network_tick(void);
bool companion_network_is_connected(void);
bool companion_network_time_valid(void);
/* Copy the current STA IPv4 address as text; "-" when unavailable. */
void companion_network_get_ip(char *out, size_t capacity);
void companion_network_set_manual_time(int64_t epoch);
esp_err_t companion_network_apply_config(const companion_config_t *config);
esp_err_t companion_network_set_brightness(uint8_t brightness);
void companion_network_request_restart(void);

#ifdef __cplusplus
}
#endif
