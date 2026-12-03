#pragma once

#include <stdbool.h>

#include "companion_model.h"
#include "companion_pet.h"
#include "config_store.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Shared service layer: both HTTPS handlers and BLE transport call these. */

companion_pet_action_result_t deskpal_service_pet_action(companion_pet_action_t action);
void deskpal_service_timer_focus(bool continuous);
void deskpal_service_timer_companion(void);
void deskpal_service_timer_standby(void);
void deskpal_service_request_restart(void);
bool deskpal_service_start_legacy(void);
bool deskpal_service_token_valid(const char *token);
esp_err_t deskpal_service_config_get(companion_config_t *out);
esp_err_t deskpal_service_config_apply(const companion_config_t *config);

#ifdef __cplusplus
}
#endif
