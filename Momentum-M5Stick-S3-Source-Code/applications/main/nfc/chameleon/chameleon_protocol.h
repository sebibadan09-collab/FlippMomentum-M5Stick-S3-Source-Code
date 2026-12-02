#pragma once
#include "chameleon.h"
#include <string.h>

typedef struct {
    uint8_t bytes[CHAMELEON_RESP_DATA_MAX + 10];
    size_t length;
} ChameleonParser;

static inline uint8_t chameleon_protocol_lrc(const uint8_t* bytes, size_t count) {
    uint8_t sum = 0;
    for(size_t i = 0; i < count; ++i) sum += bytes[i];
    return (uint8_t)-sum;
}

static inline size_t chameleon_protocol_encode(
    uint16_t command, const uint8_t* data, size_t length, uint8_t* frame, size_t capacity) {
    if(length > CHAMELEON_RESP_DATA_MAX || capacity < length + 10 || (!data && length)) return 0;
    frame[0] = 0x11; frame[1] = 0xef;
    frame[2] = command >> 8; frame[3] = command;
    frame[4] = frame[5] = 0;
    frame[6] = length >> 8; frame[7] = length;
    frame[8] = chameleon_protocol_lrc(frame, 8);
    if(length) memcpy(frame + 9, data, length);
    frame[9 + length] = chameleon_protocol_lrc(frame + 9, length);
    return length + 10;
}

/* Byte-wise input handles fragmented/coalesced NUS notifications and resyncs
 * after bad header/data checksums without publishing a corrupt response. */
static inline bool chameleon_protocol_feed(ChameleonParser* parser, uint8_t byte, ChameleonResp* out) {
    if(parser->length == sizeof(parser->bytes)) {
        memmove(parser->bytes, parser->bytes + 1, --parser->length);
    }
    parser->bytes[parser->length++] = byte;
    while(parser->length >= 2) {
        uint8_t* frame = parser->bytes;
        if(frame[0] == 0x11 && frame[1] == 0xef) {
            if(parser->length < 9) return false;
            size_t length = ((size_t)frame[6] << 8) | frame[7];
            if(length <= CHAMELEON_RESP_DATA_MAX && chameleon_protocol_lrc(frame, 9) == 0) {
                if(parser->length < length + 10) return false;
                if(chameleon_protocol_lrc(frame + 9, length + 1) == 0) {
                    out->command = ((uint16_t)frame[2] << 8) | frame[3];
                    out->status = ((uint16_t)frame[4] << 8) | frame[5];
                    out->data_len = length;
                    if(length) memcpy(out->data, frame + 9, length);
                    parser->length -= length + 10;
                    memmove(frame, frame + length + 10, parser->length);
                    return true;
                }
            }
        }
        memmove(frame, frame + 1, --parser->length);
    }
    return false;
}

typedef struct {
    uint8_t uid[10], uid_len, atqa[2], sak;
} ChameleonTag;

static inline bool chameleon_protocol_tag(const uint8_t* data, size_t length, ChameleonTag* tag) {
    if(!data || length < 1) return false;
    size_t uid_len = data[0];
    if(uid_len != 4 && uid_len != 7 && uid_len != 10) return false;
    size_t base = uid_len + 4;
    if(length < base) return false;
    /* Older scan replies end at SAK; current firmware adds ATS length/data. */
    if(length > base && data[base] > length - base - 1) return false;
    memcpy(tag->uid, data + 1, uid_len);
    tag->uid_len = uid_len;
    memcpy(tag->atqa, data + 1 + uid_len, 2); /* wire order, as used by Flipper */
    tag->sak = data[3 + uid_len];
    return true;
}

static inline bool chameleon_protocol_is_classic(uint8_t sak) {
    sak &= 0x7f;
    return sak == 0x08 || sak == 0x09 || sak == 0x18;
}

static inline size_t chameleon_protocol_raw(const uint8_t* data, size_t length, uint8_t* payload) {
    if(!data || length == 0 || length > 240) return 0;
    /* Activate the field before auto-select. HF14A_SCAN tears the field down.
     * This does not change RF gain/power; it makes a normal read exchange work. */
    payload[0] = 0xf4;
    payload[1] = 0; payload[2] = 200;
    uint16_t bits = length * 8;
    payload[3] = bits >> 8; payload[4] = bits;
    memcpy(payload + 5, data, length);
    return length + 5;
}
