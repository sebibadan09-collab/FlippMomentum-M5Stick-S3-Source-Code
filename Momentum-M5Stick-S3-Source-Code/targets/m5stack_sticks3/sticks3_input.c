#include "sticks3_input.h"

#define DEBOUNCE_MS 12U
#define DOUBLE_MS 250U
#define HOLD_MS 600U
#define REPEAT_MS 200U

static bool changed(StickS3Button* button, bool raw, uint32_t now) {
    if(raw != button->raw) {
        button->raw = raw;
        button->changed_at = now;
    }
    if(raw == button->down || now - button->changed_at < DEBOUNCE_MS) return false;
    button->down = raw;
    if(raw) button->pressed_at = now;
    return true;
}

static void pulse(InputKey key, StickS3Emit emit, void* context) {
    emit(key, InputTypePress, context);
    emit(key, InputTypeShort, context);
    emit(key, InputTypeRelease, context);
}

void sticks3_input_poll(StickS3Input* s, bool a, bool b, uint32_t now,
                       StickS3Emit emit, void* context) {
    /* A key held during reset must not unlock a PIN or launch an application. */
    if(!s->armed) {
        if(!a && !b) s->armed = true;
        return;
    }
    bool ac = changed(&s->a, a, now);
    bool bc = changed(&s->b, b, now);

    /* A is a real held OK key, including Long/Repeat/Release. Control Center's
     * 2.5 s brightness hold and applications relying on held keys retain it. */
    if(ac && s->a.down) {
        if(s->pending && !s->b.down) {
            pulse(s->horizontal ? InputKeyRight : InputKeyDown, emit, context);
            s->pending = false;
        }
        s->a_consumed = s->b.down;
        s->a_long = false;
        emit(InputKeyOk, InputTypePress, context);
    }
    if(bc && s->b.down) {
        s->b_long = false;
        s->b_second = s->pending && now - s->pending_at <= DOUBLE_MS;
        if(!s->b_second) {
            if(s->pending) {
                pulse(s->horizontal ? InputKeyRight : InputKeyDown, emit, context);
                s->pending = false;
            }
            s->horizontal = s->a.down && !s->a_long;
        }
        if(s->a.down) s->a_consumed = true;
    }
    if(s->b.down && !s->b_long && now - s->b.pressed_at >= HOLD_MS) {
        s->b_long = true;
        s->pending = false;
        pulse(InputKeyBack, emit, context);
    }
    if(bc && !s->b.down && !s->b_long) {
        if(s->b_second) {
            s->pending = false;
            pulse(s->horizontal ? InputKeyLeft : InputKeyUp, emit, context);
        } else {
            s->pending = true;
            s->pending_at = now;
        }
    }
    if(s->pending && !s->b.down && now - s->pending_at >= DOUBLE_MS) {
        s->pending = false;
        pulse(s->horizontal ? InputKeyRight : InputKeyDown, emit, context);
    }
    if(s->a.down && !s->a_consumed) {
        if(!s->a_long && now - s->a.pressed_at >= HOLD_MS) {
            s->a_long = true;
            s->repeat_at = now;
            emit(InputKeyOk, InputTypeLong, context);
        } else if(s->a_long && now - s->repeat_at >= REPEAT_MS) {
            s->repeat_at = now;
            emit(InputKeyOk, InputTypeRepeat, context);
        }
    }
    if(ac && !s->a.down) {
        if(!s->a_consumed && !s->a_long) emit(InputKeyOk, InputTypeShort, context);
        emit(InputKeyOk, InputTypeRelease, context);
    }
}
