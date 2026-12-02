#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <assert.h>
typedef int esp_err_t;
enum {ESP_OK, ESP_FAIL, GPIO_NUM_NC = -1, GPIO_PULLUP_ONLY = 1,
      RMT_CLK_SRC_DEFAULT, GPTIMER_CLK_SRC_DEFAULT, GPTIMER_COUNT_UP};
#define ESP_ERROR_CHECK(x) assert((x) == ESP_OK)
#define IRAM_ATTR
#define pdMS_TO_TICKS(ms) (ms)
#define portMAX_DELAY UINT32_MAX
#define pdPASS 1
#define MALLOC_CAP_INTERNAL 0x800
#define MALLOC_CAP_8BIT 4
typedef int* SemaphoreHandle_t;
typedef void* rmt_channel_handle_t;
typedef void* rmt_encoder_handle_t;
typedef void* gptimer_handle_t;
typedef struct {
    unsigned duration0:15, level0:1, duration1:15, level1:1;
} rmt_symbol_word_t;
typedef struct {
    int clk_src, resolution_hz, mem_block_symbols, gpio_num, trans_queue_depth;
    struct {unsigned invert_in, invert_out, with_dma;} flags;
} rmt_rx_channel_config_t;
typedef rmt_rx_channel_config_t rmt_tx_channel_config_t;
typedef struct {
    uint32_t signal_range_min_ns, signal_range_max_ns;
    struct {bool en_partial_rx;} flags;
} rmt_receive_config_t;
typedef struct {size_t num_symbols; rmt_symbol_word_t* received_symbols;} rmt_rx_done_event_data_t;
typedef struct {bool (*on_recv_done)(rmt_channel_handle_t, const rmt_rx_done_event_data_t*, void*);} rmt_rx_event_callbacks_t;
typedef struct {int loop_count; struct {int eot_level;} flags;} rmt_transmit_config_t;
typedef struct {
    uint32_t frequency_hz; float duty_cycle;
    struct {bool polarity_active_low, always_on;} flags;
} rmt_carrier_config_t;
typedef struct {int unused;} rmt_copy_encoder_config_t;
typedef struct {int clk_src, direction, resolution_hz;} gptimer_config_t;
typedef struct {uint64_t alarm_count, reload_count; struct {bool auto_reload_on_alarm;} flags;} gptimer_alarm_config_t;
typedef struct {uint64_t count_value;} gptimer_alarm_event_data_t;
typedef struct {bool (*on_alarm)(gptimer_handle_t, const gptimer_alarm_event_data_t*, void*);} gptimer_event_callbacks_t;
int rmt_new_rx_channel(const rmt_rx_channel_config_t*, rmt_channel_handle_t*);
int rmt_new_tx_channel(const rmt_tx_channel_config_t*, rmt_channel_handle_t*);
int rmt_rx_register_event_callbacks(rmt_channel_handle_t, const rmt_rx_event_callbacks_t*, void*);
int rmt_enable(rmt_channel_handle_t);
int rmt_disable(rmt_channel_handle_t);
int rmt_del_channel(rmt_channel_handle_t);
int rmt_receive(rmt_channel_handle_t, void*, size_t, const rmt_receive_config_t*);
int rmt_transmit(rmt_channel_handle_t, rmt_encoder_handle_t, const void*, size_t, const rmt_transmit_config_t*);
int rmt_tx_wait_all_done(rmt_channel_handle_t, int);
int rmt_apply_carrier(rmt_channel_handle_t, const rmt_carrier_config_t*);
int rmt_new_copy_encoder(const rmt_copy_encoder_config_t*, rmt_encoder_handle_t*);
int rmt_del_encoder(rmt_encoder_handle_t);
int gpio_set_pull_mode(int, int);
int gpio_set_level(int, int);
int gptimer_new_timer(const gptimer_config_t*, gptimer_handle_t*);
int gptimer_set_alarm_action(gptimer_handle_t, const gptimer_alarm_config_t*);
int gptimer_register_event_callbacks(gptimer_handle_t, const gptimer_event_callbacks_t*, void*);
int gptimer_enable(gptimer_handle_t);
int gptimer_disable(gptimer_handle_t);
int gptimer_del_timer(gptimer_handle_t);
int gptimer_set_raw_count(gptimer_handle_t, uint64_t);
int gptimer_start(gptimer_handle_t);
int gptimer_stop(gptimer_handle_t);
SemaphoreHandle_t xSemaphoreCreateBinary(void);
int xSemaphoreGive(SemaphoreHandle_t);
int xSemaphoreTake(SemaphoreHandle_t, unsigned);
void vSemaphoreDelete(SemaphoreHandle_t);
int xTaskCreate(void (*fn)(void*), const char*, unsigned, void*, unsigned, void*);
void vTaskDelete(void*);
void* heap_caps_malloc(size_t, unsigned);
void heap_caps_free(void*);
