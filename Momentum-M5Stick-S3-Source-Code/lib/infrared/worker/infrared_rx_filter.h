#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A raw timing record starts on a mark, followed by alternating spaces/marks.
 * Qualify the record without deleting, merging or changing any of its timings. */
static inline bool infrared_rx_raw_has_mark(
    const uint32_t* timings, size_t count, uint32_t minimum_mark_us) {
    if(!timings || count < 2) return false;
    for(size_t i = 0; i < count; i += 2) {
        if(timings[i] >= minimum_mark_us) return true;
    }
    return false;
}
