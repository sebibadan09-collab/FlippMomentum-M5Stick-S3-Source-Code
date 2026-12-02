#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
typedef int esp_err_t;
enum { ESP_OK, ESP_FAIL, I2C_NUM_0 = 0, I2C_NUM_1 = 1,
       I2C_MODE_MASTER = 1, GPIO_MODE_OUTPUT = 1,
       GPIO_PULLUP_ENABLE = 1, GPIO_PULLUP_ONLY = 1 };
typedef struct {
    int mode, sda_io_num, scl_io_num, sda_pullup_en, scl_pullup_en;
    struct { unsigned clk_speed; } master;
} i2c_config_t;
typedef unsigned TickType_t;
#define pdMS_TO_TICKS(ms) (ms)
#define portMAX_DELAY UINT32_MAX
typedef int StaticSemaphore_t;
typedef int* SemaphoreHandle_t;
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
int gpio_set_level(int pin, int level);
int gpio_set_direction(int pin, int mode);
int gpio_set_pull_mode(int pin, int pull);
int i2c_param_config(int bus, const i2c_config_t* config);
int i2c_driver_install(int bus, int mode, int rx, int tx, int flags);
int i2c_master_write_read_device(int bus, uint8_t address, const uint8_t* write, size_t write_len,
                               void* read, size_t read_len, TickType_t timeout);
int i2c_master_write_to_device(int bus, uint8_t address, const uint8_t* data, size_t length, TickType_t timeout);
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t* storage);
int xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t timeout);
int xSemaphoreGive(SemaphoreHandle_t mutex);
void vTaskDelay(TickType_t ticks);
int64_t esp_timer_get_time(void);
