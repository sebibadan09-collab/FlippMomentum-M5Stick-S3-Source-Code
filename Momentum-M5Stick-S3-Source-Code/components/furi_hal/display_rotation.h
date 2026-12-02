#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Rotate the GUI in software, retaining the panel's calibrated GRAM offsets. */
static inline bool display_rotation_pixel(
    const uint8_t* data, unsigned rotation, unsigned x, unsigned y) {
    unsigned sx, sy;
    switch(rotation) {
    case 1: sx = y; sy = 63 - x; break;
    case 2: sx = 127 - x; sy = 63 - y; break;
    case 3: sx = 127 - y; sy = x; break;
    default: sx = x; sy = y; break;
    }
    return (data[(sy / 8) * 128 + sx] & (1U << (sy % 8))) != 0;
}
