#include <assert.h>
#include <stdio.h>
#include "chameleon_protocol.h"

/* Independent on-wire fixtures follow upstream ChameleonUltra's protocol. */
static const uint8_t scan_reply[] = {
    0x11,0xef,0x07,0xd0,0x00,0x00,0x00,0x0c,0x1d,
    0x07,0x04,0xa1,0xb2,0xc3,0xd4,0xe5,0xf6,0x44,0x00,0x00,0x00,0xec};
static const uint8_t reader_request[] = {0x11,0xef,0x03,0xe9,0,0,0,1,0x13,1,0xff};

static unsigned feed(ChameleonParser* parser, const uint8_t* bytes, size_t count, ChameleonResp* out) {
    unsigned frames = 0;
    for(size_t i = 0; i < count; ++i) {
        if(chameleon_protocol_feed(parser, bytes[i], out)) ++frames;
        assert(parser->length < sizeof(parser->bytes));
    }
    return frames;
}

int main(void) {
    ChameleonParser parser = {0};
    ChameleonResp response;
    uint8_t frame[CHAMELEON_RESP_DATA_MAX + 10];
    uint8_t reader = 1;
    assert(chameleon_protocol_encode(1001, &reader, 1, frame, sizeof(frame)) == sizeof(reader_request));
    assert(memcmp(frame, reader_request, sizeof(reader_request)) == 0);
    assert(!chameleon_protocol_encode(1001, NULL, 1, frame, sizeof(frame)));
    assert(!chameleon_protocol_encode(1001, &reader, 1, frame, 10));
    for(size_t split = 0; split < sizeof(scan_reply); ++split) {
        parser.length = 0;
        assert(feed(&parser, scan_reply, split, &response) == 0);
        assert(feed(&parser, scan_reply + split, sizeof(scan_reply) - split, &response) == 1);
        assert(response.command == 2000 && response.status == 0 && response.data_len == 12);
        ChameleonTag tag;
        assert(chameleon_protocol_tag(response.data, response.data_len, &tag));
        assert(tag.uid_len == 7 && tag.uid[0] == 4 && tag.uid[6] == 0xf6);
        assert(tag.atqa[0] == 0x44 && tag.atqa[1] == 0 && tag.sak == 0);
    }
    for(size_t corrupt = 0; corrupt < sizeof(scan_reply); ++corrupt) {
        memcpy(frame, scan_reply, sizeof(scan_reply)); frame[corrupt] ^= 1;
        parser.length = 0;
        assert(feed(&parser, frame, sizeof(scan_reply), &response) == 0);
        assert(feed(&parser, scan_reply, sizeof(scan_reply), &response) == 1);
    }
    parser.length = 0;
    assert(feed(&parser, scan_reply, sizeof(scan_reply), &response) == 1);
    assert(feed(&parser, scan_reply, sizeof(scan_reply), &response) == 1);
    memcpy(frame, reader_request, sizeof(reader_request));
    frame[4] = 1; frame[5] = 0x68; frame[8] = 0xaa;
    assert(feed(&parser, frame, sizeof(reader_request), &response) == 1);
    assert(response.status == 0x0168); /* Never truncate 16-bit status. */

    ChameleonTag tag;
    const uint8_t classic[] = {4,0x11,0x22,0x33,0x44,4,0,8};
    assert(chameleon_protocol_tag(classic, sizeof(classic), &tag));
    for(size_t n = 0; n < sizeof(classic); ++n) assert(!chameleon_protocol_tag(classic, n, &tag));
    uint8_t bad_tag[] = {4,1,2,3,4,4,0,0x20,4,1};
    assert(!chameleon_protocol_tag(bad_tag, sizeof(bad_tag), &tag));
    assert(chameleon_protocol_is_classic(8) && chameleon_protocol_is_classic(9));
    assert(chameleon_protocol_is_classic(0x18) && chameleon_protocol_is_classic(0x88));
    assert(!chameleon_protocol_is_classic(0x20) && !chameleon_protocol_is_classic(0));
    uint8_t raw[240] = {0}, payload[245];
    const unsigned lengths[] = {1,31,32,240};
    for(unsigned i = 0; i < 4; ++i) {
        size_t n = lengths[i];
        assert(chameleon_protocol_raw(raw, n, payload) == n + 5);
        assert(payload[0] == 0xf4 && payload[1] == 0 && payload[2] == 200);
        assert((((unsigned)payload[3] << 8) | payload[4]) == n * 8);
    }
    assert(!chameleon_protocol_raw(raw, 0, payload));
    assert(!chameleon_protocol_raw(raw, 241, payload));
    puts("Chameleon: protocol fixtures, fragments, checksum rejection, ATQA/ATS, status and RAW lengths pass");
}
