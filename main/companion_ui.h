#pragma once

#include "companion_model.h"
#include "companion_behavior.h"
#include "deskpal_sprites.h"

#ifdef __cplusplus
extern "C" {
#endif

void companion_ui_init(void);
void companion_ui_render(const companion_state_t *state);
companion_behavior_t *companion_ui_behavior(void);

/* Sprite for a successful care action at the 10 Hz UI tick.
 * Adult, child, and teen feeding share the 2-frame year-ring pair. */
deskpal_sprite_id_t companion_ui_successful_action_sprite(uint8_t stage,
                                                         companion_pet_action_t action,
                                                         uint32_t tick10);

#ifdef __cplusplus
}
#endif
