#pragma once
#include <stdint.h>
typedef int esp_err_t;
typedef enum {
    ESP_PWR_LVL_N24 = 0, ESP_PWR_LVL_N21, ESP_PWR_LVL_N18,
    ESP_PWR_LVL_N15, ESP_PWR_LVL_N12, ESP_PWR_LVL_N9, ESP_PWR_LVL_N6,
    ESP_PWR_LVL_N3, ESP_PWR_LVL_N0, ESP_PWR_LVL_P3, ESP_PWR_LVL_P6,
    ESP_PWR_LVL_P9, ESP_PWR_LVL_P12, ESP_PWR_LVL_P15, ESP_PWR_LVL_P18,
    ESP_PWR_LVL_P20
} esp_power_level_t;
typedef enum {
    ESP_BLE_PWR_TYPE_CONN_HDL0, ESP_BLE_PWR_TYPE_ADV = 9,
    ESP_BLE_PWR_TYPE_SCAN, ESP_BLE_PWR_TYPE_DEFAULT
} esp_ble_power_type_t;
typedef struct {
    uint32_t magic;
    uint8_t txpwr_dft;
    uint8_t preserved[7];
} esp_bt_controller_config_t;
