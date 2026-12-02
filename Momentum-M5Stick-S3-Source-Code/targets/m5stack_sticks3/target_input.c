#include "target_input.h"
#include "sticks3_input.h"
#include <boards/board.h>
#include <driver/gpio.h>
#include <esp_timer.h>

static StickS3Input keys;
static uint32_t key_sequence[InputKeyMAX];
typedef struct { FuriPubSub* pubsub; uint32_t* counter; } Publisher;

static void publish(InputKey key, InputType type, void* context) {
    Publisher* p = context;
    if(type == InputTypePress) key_sequence[key] = ++(*p->counter);
    InputEvent event = {
        .sequence_source = INPUT_SEQUENCE_SOURCE_BUTTONS,
        .sequence_counter = key_sequence[key],
        .key = key, .type = type,
    };
    furi_pubsub_publish(p->pubsub, &event);
}

void target_input_init(void) {
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << BOARD_PIN_BUTTON_BOOT) | (1ULL << BOARD_PIN_BUTTON_KEY),
        .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
}

void target_input_poll(FuriPubSub* pubsub, uint32_t* sequence_counter) {
    Publisher p = {.pubsub = pubsub, .counter = sequence_counter};
    sticks3_input_poll(&keys,
        gpio_get_level(BOARD_PIN_BUTTON_BOOT) == 0,
        gpio_get_level(BOARD_PIN_BUTTON_KEY) == 0,
        (uint32_t)(esp_timer_get_time() / 1000), publish, &p);
}
