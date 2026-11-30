#pragma once

#include "companion_model.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Start the low-priority background weather synchronicity task. */
void companion_weather_start(void);

/* Wake the background task to re-fetch immediately (e.g. after city change). */
void companion_weather_trigger_refresh(void);

/* Map Open-Meteo WMO weather_code to the 4 ambient atmosphere categories. */
companion_weather_t companion_weather_from_wmo(int wmo_code);

#ifdef __cplusplus
}
#endif
