#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <input.h>

typedef void (*StickS3Emit)(InputKey key, InputType type, void* context);
typedef struct {
    bool raw, down;
    uint32_t changed_at, pressed_at;
} StickS3Button;
typedef struct {
    StickS3Button a, b;
    bool armed, a_consumed, a_long, b_long, b_second, pending, horizontal;
    uint32_t pending_at, repeat_at;
} StickS3Input;

void sticks3_input_poll(StickS3Input* state, bool a, bool b, uint32_t now_ms,
                       StickS3Emit emit, void* context);
