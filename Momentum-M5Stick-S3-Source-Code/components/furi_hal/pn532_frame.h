#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* A normal PN532 response WITHOUT an I2C-ready byte or SPI opcode. Validate
 * length/checksums before copying: external modules are untrusted input. */
static inline bool pn532_frame_payload(const uint8_t* frame, size_t size, uint8_t command,
                                      const uint8_t** payload, size_t* length) {
    if(size < 9 || frame[0] || frame[1] || frame[2] != 0xff) return false;
    size_t len = frame[3];
    if(len < 2 || len + 7 > size || (uint8_t)(frame[3] + frame[4]) != 0 ||
       frame[5] != 0xd5 || frame[6] != (uint8_t)(command + 1) || frame[len + 6]) return false;
    uint8_t sum = 0;
    for(size_t i = 5; i <= len + 5; ++i) sum += frame[i];
    if(sum) return false;
    *payload = frame + 7;
    *length = len - 2;
    return true;
}
