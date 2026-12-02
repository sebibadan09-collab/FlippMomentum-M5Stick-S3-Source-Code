/* Compile against the real button state machine and PN532 frame decoder. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "sticks3_input.h"
#include "pn532_frame.h"

typedef struct { InputKey key; InputType type; } Event;
static StickS3Input state;
static Event events[2048];
static unsigned event_count;
static uint32_t clock_ms;
static bool a, b;
static void emit(InputKey key, InputType type, void* context) {
    (void)context;
    assert(event_count < 2048);
    events[event_count++] = (Event){key, type};
}
static void advance(unsigned ms) {
    for(unsigned i = 0; i < ms; ++i)
        sticks3_input_poll(&state, a, b, ++clock_ms, emit, NULL);
}
static void reset(void) {
    memset(&state, 0, sizeof(state));
    a = b = false; event_count = 0; clock_ms = 0;
    advance(20);
}
static void press_a(unsigned duration) { a = true; advance(duration); a = false; advance(20); }
static void press_b(unsigned duration) { b = true; advance(duration); b = false; advance(20); }
static unsigned count(InputKey key, InputType type) {
    unsigned n = 0;
    for(unsigned i = 0; i < event_count; ++i) n += events[i].key == key && events[i].type == type;
    return n;
}
static void balanced(void) {
    for(unsigned key = 0; key < InputKeyMAX; ++key) {
        int held = 0;
        for(unsigned i = 0; i < event_count; ++i) {
            if(events[i].key != (InputKey)key) continue;
            if(events[i].type == InputTypePress) assert(++held == 1);
            if(events[i].type == InputTypeRelease) assert(--held == 0);
        }
        assert(held == 0);
    }
}
static void test_input(void) {
    reset(); press_a(80);
    assert(count(InputKeyOk, InputTypeShort) == 1); balanced();
    reset();
    for(unsigned i = 0; i < 5; ++i) { a = true; advance(4); a = false; advance(4); }
    advance(300); assert(event_count == 0);
    reset(); press_b(80);
    assert(event_count == 0); advance(250);
    assert(count(InputKeyDown, InputTypeShort) == 1); balanced();
    reset(); press_b(60); advance(70); press_b(60); advance(300);
    assert(count(InputKeyUp, InputTypeShort) == 1);
    assert(count(InputKeyDown, InputTypeShort) == 0); balanced();
    reset(); press_b(900); advance(300);
    assert(count(InputKeyBack, InputTypeShort) == 1);
    assert(count(InputKeyDown, InputTypeShort) == 0); balanced();
    reset();
    a = true; advance(40); press_b(60); a = false; advance(300);
    assert(count(InputKeyRight, InputTypeShort) == 1);
    assert(count(InputKeyOk, InputTypeShort) == 0); balanced();
    reset();
    a = true; advance(40); press_b(60); advance(50); press_b(60); a = false; advance(300);
    assert(count(InputKeyLeft, InputTypeShort) == 1);
    assert(count(InputKeyOk, InputTypeShort) == 0); balanced();
    reset(); press_a(2800);
    assert(count(InputKeyOk, InputTypeLong) == 1);
    assert(count(InputKeyOk, InputTypeRepeat) >= 10);
    assert(count(InputKeyOk, InputTypeShort) == 0); balanced();
    reset(); for(unsigned i = 0; i < 3; ++i) press_b(650);
    assert(count(InputKeyBack, InputTypeShort) == 3); balanced();
    reset(); clock_ms = UINT32_MAX - 120;
    press_b(80); advance(300);
    assert(count(InputKeyDown, InputTypeShort) == 1); balanced();
    reset(); press_b(60); press_a(60); advance(300);
    assert(events[0].key == InputKeyDown);
    assert(count(InputKeyDown, InputTypeShort) == 1);
    assert(count(InputKeyOk, InputTypeShort) == 1); balanced();
    reset(); memset(&state, 0, sizeof(state)); a = true; advance(3000); a = false; advance(20);
    assert(event_count == 0); press_a(70);
    assert(count(InputKeyOk, InputTypeShort) == 1); balanced();
    /* Fast randomized transitions must never leave a logical key held. */
    reset(); uint32_t rng = 1;
    for(unsigned i = 0; i < 300; ++i) {
        rng = rng * 1664525U + 1013904223U;
        a = (rng & 1) != 0; b = (rng & 2) != 0;
        advance(14 + ((rng >> 16) % 100));
    }
    a = b = false; advance(400); balanced();
}

static void test_frames(void) {
    const uint8_t version[] = {0,0,0xff,6,0xfa,0xd5,3,0x32,1,6,7,0xe8,0};
    uint8_t frame[264];
    const uint8_t* payload;
    size_t length;
    assert(pn532_frame_payload(version, sizeof(version), 2, &payload, &length));
    assert(length == 4 && payload[0] == 0x32);
    for(unsigned size = 0; size < sizeof(version); ++size)
        assert(!pn532_frame_payload(version, size, 2, &payload, &length));
    for(unsigned i = 0; i < sizeof(version); ++i) {
        memcpy(frame, version, sizeof(version)); frame[i] ^= 1;
        assert(!pn532_frame_payload(frame, sizeof(version), 2, &payload, &length));
    }
    assert(!pn532_frame_payload(version, sizeof(version), 3, &payload, &length));
    for(unsigned len = 2; len <= 255; ++len) {
        memset(frame, 0, sizeof(frame));
        frame[2] = 0xff; frame[3] = (uint8_t)len; frame[4] = (uint8_t)(256U - len);
        frame[5] = 0xd5; frame[6] = 3; frame[len + 5] = (uint8_t)-(0xd5 + 3);
        assert(pn532_frame_payload(frame, len + 7, 2, &payload, &length));
        assert(length == len - 2);
        assert(!pn532_frame_payload(frame, len + 6, 2, &payload, &length));
    }
    uint32_t rng = 5;
    for(unsigned n = 0; n < 10000; ++n) {
        for(unsigned i = 0; i < sizeof(frame); ++i) {
            rng = rng * 1664525U + 1013904223U; frame[i] = rng >> 24;
        }
        if(pn532_frame_payload(frame, n % sizeof(frame), 2, &payload, &length))
            assert(payload >= frame && payload + length + 2 <= frame + (n % sizeof(frame)));
    }
}

int main(void) {
    test_input(); test_frames();
    puts("PASS: StickS3 buttons, holds, chords, debounce, wraparound and PN532 frames");
    return 0;
}
