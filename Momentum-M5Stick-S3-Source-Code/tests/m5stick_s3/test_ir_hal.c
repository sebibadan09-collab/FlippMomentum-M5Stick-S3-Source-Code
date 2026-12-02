/* Actual IR HAL, simulated RMT/GPTimer: no physical IR is transmitted. */
#include "hal.h"
#include "furi_hal_infrared.h"
#include <stdio.h>

static int rx_token, tx_token, encoder_token, timer_token, semaphore;
static bool quiet, powered, receive_mode;
static int expected_rx_gpio = 42, expected_tx_gpio = 46;
static unsigned receives, timer_starts, captures, timeouts, tx_packets, sent, tx_position;
static rmt_rx_event_callbacks_t rx_callbacks;
static gptimer_event_callbacks_t timer_callbacks;

bool furi_hal_speaker_acquire_quiet(uint32_t timeout) {
    (void)timeout; assert(!quiet && !powered); return quiet = true;
}
void furi_hal_speaker_release(void) { assert(quiet && !powered); quiet = false; }
bool sticks3_ir_acquire(bool receiving) {
    assert(!powered && (!receiving || quiet)); powered = true; receive_mode = receiving; return true;
}
bool sticks3_ir_release(void) { assert(powered); powered = false; return true; }
int rmt_new_rx_channel(const rmt_rx_channel_config_t* cfg, rmt_channel_handle_t* out) {
    assert(powered && receive_mode && quiet);
    assert(cfg->gpio_num == expected_rx_gpio && cfg->resolution_hz == 1000000 && cfg->flags.invert_in);
    assert(cfg->mem_block_symbols == 128); *out = &rx_token; return ESP_OK;
}
int rmt_rx_register_event_callbacks(rmt_channel_handle_t ch, const rmt_rx_event_callbacks_t* cb, void* ctx) {
    (void)ctx; assert(ch == &rx_token); rx_callbacks = *cb; return ESP_OK;
}
int rmt_enable(rmt_channel_handle_t ch) { (void)ch; return ESP_OK; }
int rmt_disable(rmt_channel_handle_t ch) { (void)ch; return ESP_OK; }
int rmt_del_channel(rmt_channel_handle_t ch) { (void)ch; return ESP_OK; }
int rmt_receive(rmt_channel_handle_t ch, void* data, size_t size, const rmt_receive_config_t* cfg) {
    (void)data; assert(ch == &rx_token && size >= 512);
    assert(cfg->signal_range_max_ns == 20000000); ++receives; return ESP_OK;
}
int gpio_set_pull_mode(int pin, int mode) { assert(pin == expected_rx_gpio && mode == GPIO_PULLUP_ONLY); return ESP_OK; }
int gpio_set_level(int pin, int level) { assert(pin == expected_tx_gpio && level == 0); return ESP_OK; }
int gptimer_new_timer(const gptimer_config_t* cfg, gptimer_handle_t* out) {
    assert(cfg->resolution_hz == 1000000); *out = &timer_token; return ESP_OK;
}
int gptimer_set_alarm_action(gptimer_handle_t h, const gptimer_alarm_config_t* cfg) {
    assert(h == &timer_token && cfg->alarm_count == 150000); return ESP_OK;
}
int gptimer_register_event_callbacks(gptimer_handle_t h, const gptimer_event_callbacks_t* cb, void* ctx) {
    (void)ctx; assert(h == &timer_token); timer_callbacks = *cb; return ESP_OK;
}
int gptimer_enable(gptimer_handle_t h) { (void)h; return ESP_OK; }
int gptimer_disable(gptimer_handle_t h) { (void)h; return ESP_OK; }
int gptimer_del_timer(gptimer_handle_t h) { (void)h; return ESP_OK; }
int gptimer_set_raw_count(gptimer_handle_t h, uint64_t count) { (void)h; assert(count == 0); return ESP_OK; }
int gptimer_start(gptimer_handle_t h) { (void)h; ++timer_starts; return ESP_OK; }
int gptimer_stop(gptimer_handle_t h) { (void)h; return ESP_OK; }
static void capture(void* ctx, bool mark, uint32_t duration) {
    (void)ctx;
    const uint32_t durations[] = {9000, 4500, 560, 50000};
    assert(duration == durations[captures] && mark == (captures % 2 == 0)); ++captures;
}
static void timeout(void* ctx) { (void)ctx; ++timeouts; }
int rmt_new_tx_channel(const rmt_tx_channel_config_t* cfg, rmt_channel_handle_t* out) {
    assert(powered && !receive_mode && !quiet);
    assert(cfg->gpio_num == expected_tx_gpio && !cfg->flags.invert_out); *out = &tx_token; return ESP_OK;
}
int rmt_apply_carrier(rmt_channel_handle_t h, const rmt_carrier_config_t* cfg) {
    assert(h == &tx_token && cfg->frequency_hz == 38000 && cfg->duty_cycle == 0.33f);
    assert(!cfg->flags.polarity_active_low && !cfg->flags.always_on); return ESP_OK;
}
int rmt_new_copy_encoder(const rmt_copy_encoder_config_t* cfg, rmt_encoder_handle_t* out) {
    (void)cfg; *out = &encoder_token; return ESP_OK;
}
int rmt_del_encoder(rmt_encoder_handle_t h) { (void)h; return ESP_OK; }
int rmt_transmit(rmt_channel_handle_t h, rmt_encoder_handle_t encoder, const void* data, size_t bytes,
                 const rmt_transmit_config_t* cfg) {
    assert(h == &tx_token && encoder == &encoder_token && cfg->flags.eot_level == 0);
    const rmt_symbol_word_t* s = data;
    assert(bytes == 2 * sizeof(*s));
    assert(s[0].duration0 == 9000 && s[0].level0 == 1);
    assert(s[0].duration1 == 4500 && s[0].level1 == 0);
    assert(s[1].duration0 == 560 && s[1].level0 == 1);
    ++tx_packets; return ESP_OK;
}
int rmt_tx_wait_all_done(rmt_channel_handle_t h, int timeout_value) { (void)h; (void)timeout_value; return ESP_OK; }
SemaphoreHandle_t xSemaphoreCreateBinary(void) { semaphore = 0; return &semaphore; }
int xSemaphoreGive(SemaphoreHandle_t s) { assert(s == &semaphore); *s = 1; return 1; }
int xSemaphoreTake(SemaphoreHandle_t s, unsigned timeout_value) {
    (void)timeout_value; assert(s == &semaphore && *s); *s = 0; return 1;
}
void vSemaphoreDelete(SemaphoreHandle_t s) { assert(s == &semaphore); }
int xTaskCreate(void (*fn)(void*), const char* name, unsigned stack, void* ctx, unsigned prio, void* task) {
    (void)name; (void)stack; (void)prio; (void)task; fn(ctx); return pdPASS;
}
void vTaskDelete(void* task) { (void)task; }
void* heap_caps_malloc(size_t size, unsigned caps) {
    assert((caps & (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)) == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    return malloc(size);
}
void heap_caps_free(void* p) { free(p); }
static FuriHalInfraredTxGetDataState tx_data(void* ctx, uint32_t* duration, bool* mark) {
    (void)ctx;
    const uint32_t durations[] = {9000, 4500, 560};
    assert(tx_position < 3); *duration = durations[tx_position]; *mark = tx_position % 2 == 0;
    return ++tx_position == 3 ? FuriHalInfraredTxGetDataStateLastDone : FuriHalInfraredTxGetDataStateOk;
}
static void signal_sent(void* ctx) { (void)ctx; ++sent; }
int main(void) {
    for(unsigned run = 0; run < 8; ++run) {
        bool external_rx = (run & 1) != 0;
        bool external_tx = (run & 2) != 0;
        expected_rx_gpio = external_rx ? 44 : 42;
        expected_tx_gpio = external_tx ? 1 : 46;
        furi_hal_infrared_set_external_rx(external_rx);
        furi_hal_infrared_set_tx_output(external_tx ?
            FuriHalInfraredTxPinExtPA7 : FuriHalInfraredTxPinInternal);
        captures = receives = timer_starts = timeouts = 0;
        furi_hal_infrared_async_rx_set_capture_isr_callback(capture, NULL);
        furi_hal_infrared_async_rx_set_timeout_isr_callback(timeout, NULL);
        furi_hal_infrared_async_rx_set_timeout(150000);
        furi_hal_infrared_async_rx_start();
        rmt_symbol_word_t symbols[] = {
            {.duration0 = 9000, .level0 = 1, .duration1 = 4500, .level1 = 0},
            {.duration0 = 560, .level0 = 1, .duration1 = 0, .level1 = 0}};
        rmt_rx_done_event_data_t data = {.num_symbols = 2, .received_symbols = symbols};
        rx_callbacks.on_recv_done(&rx_token, &data, NULL);
        assert(captures == 4 && receives == 2 && timer_starts == 1);
        timer_callbacks.on_alarm(&timer_token, NULL, NULL);
        assert(timeouts == 1);
        furi_hal_infrared_async_rx_stop();
        assert(!powered && !quiet && !furi_hal_infrared_is_busy());
        tx_position = 0;
        furi_hal_infrared_async_tx_set_data_isr_callback(tx_data, NULL);
        furi_hal_infrared_async_tx_set_signal_sent_isr_callback(signal_sent, NULL);
        furi_hal_infrared_async_tx_start(38000, 0.33f);
        furi_hal_infrared_async_tx_wait_termination();
        assert(tx_packets == run + 1 && sent == run + 1 && !powered);
        assert(!furi_hal_infrared_is_busy());
    }
    puts("IR HAL: repeated RX/TX, quiet ownership, timing, carrier and cleanup pass");
}
