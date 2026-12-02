#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "display_rotation.h"

int main(void) {
    uint8_t frame[1024];
    /* Every individual source pixel must survive each rotation exactly once. */
    for(unsigned y = 0; y < 64; ++y) {
        for(unsigned x = 0; x < 128; ++x) {
            memset(frame, 0, sizeof(frame));
            frame[(y / 8) * 128 + x] = 1U << (y % 8);
            assert(display_rotation_pixel(frame, 0, x, y));
            assert(display_rotation_pixel(frame, 1, 63 - y, x));
            assert(display_rotation_pixel(frame, 2, 127 - x, 63 - y));
            assert(display_rotation_pixel(frame, 3, y, 127 - x));
        }
    }
    /* Dense asymmetric image: compare against independent forward rotation. */
    for(unsigned i = 0; i < sizeof(frame); ++i) frame[i] = (uint8_t)(i * 13 + i / 128);
    for(unsigned rotation = 0; rotation < 4; ++rotation) {
        bool rotated[128][128] = {0};
        for(unsigned y = 0; y < 64; ++y) for(unsigned x = 0; x < 128; ++x) {
            unsigned dx = x, dy = y, w = 128, h = 64;
            for(unsigned turn = 0; turn < rotation; ++turn) {
                unsigned old_x = dx;
                dx = h - 1 - dy; dy = old_x;
                unsigned old_w = w; w = h; h = old_w;
            }
            rotated[dy][dx] = (frame[(y / 8) * 128 + x] & (1U << (y % 8))) != 0;
        }
        unsigned w = rotation & 1 ? 64 : 128, h = rotation & 1 ? 128 : 64;
        for(unsigned y = 0; y < h; ++y) for(unsigned x = 0; x < w; ++x)
            assert(display_rotation_pixel(frame, rotation, x, y) == rotated[y][x]);
    }
    puts("All four GUI rotations preserve every source pixel");
}
