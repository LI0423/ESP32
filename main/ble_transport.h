#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Start the NimBLE peripheral: advertise "DeskPal" and expose STATUS. */
void deskpal_ble_start(void);

bool deskpal_ble_connected(void);

#ifdef __cplusplus
}
#endif
