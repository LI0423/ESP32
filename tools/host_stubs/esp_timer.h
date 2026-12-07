#pragma once

#include <stdint.h>

static inline int64_t esp_timer_get_time(void)
{
    /* Advance 0.1s per call so host UI tests can settle sprite transitions. */
    static int64_t now;
    now += 100000;
    return now;
}
