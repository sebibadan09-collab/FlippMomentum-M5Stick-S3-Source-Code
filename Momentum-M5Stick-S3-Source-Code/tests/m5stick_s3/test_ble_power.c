#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <esp_bt.h>
#include <boards/board.h>

esp_err_t __wrap_esp_bt_controller_init(esp_bt_controller_config_t*);
esp_err_t __wrap_esp_ble_tx_power_set(esp_ble_power_type_t, esp_power_level_t);
static esp_bt_controller_config_t seen;
static esp_power_level_t seen_power;
static esp_ble_power_type_t seen_type;
static int result;
static unsigned null_calls;

esp_err_t __real_esp_bt_controller_init(esp_bt_controller_config_t* cfg) {
    if(cfg) seen = *cfg;
    else ++null_calls;
    return result;
}
esp_err_t __real_esp_ble_tx_power_set(esp_ble_power_type_t type, esp_power_level_t power) {
    seen_type = type;
    seen_power = power;
    return result;
}
int main(void) {
    _Static_assert(BOARD_BLE_MAX_TX_POWER == ESP_PWR_LVL_P3, "StickS3 power budget");
    const esp_ble_power_type_t types[] = {
        ESP_BLE_PWR_TYPE_ADV, ESP_BLE_PWR_TYPE_DEFAULT,
        ESP_BLE_PWR_TYPE_SCAN, ESP_BLE_PWR_TYPE_CONN_HDL0
    };
    for(unsigned i = 0; i < sizeof(types)/sizeof(types[0]); ++i) {
        for(int level = ESP_PWR_LVL_N24; level <= ESP_PWR_LVL_P20; ++level) {
            result = 0x103;
            assert(__wrap_esp_ble_tx_power_set(types[i], (esp_power_level_t)level) == result);
            assert(seen_type == types[i]);
            assert(seen_power == (level > ESP_PWR_LVL_P3 ? ESP_PWR_LVL_P3 : level));
        }
    }
    /* Caller-owned defaults and every unrelated controller setting survive. */
    esp_bt_controller_config_t original = {0};
    original.magic = 0xa5000021;
    memset(original.preserved, 0xa5, sizeof(original.preserved));
    original.txpwr_dft = ESP_PWR_LVL_P9;
    const esp_bt_controller_config_t backup = original;
    result = 0x104;
    assert(__wrap_esp_bt_controller_init(&original) == result);
    assert(memcmp(&original, &backup, sizeof(original)) == 0);
    assert(seen.txpwr_dft == ESP_PWR_LVL_P3);
    seen.txpwr_dft = original.txpwr_dft;
    assert(memcmp(&seen, &original, sizeof(original)) == 0);
    original.txpwr_dft = ESP_PWR_LVL_N6;
    assert(__wrap_esp_bt_controller_init(&original) == result);
    assert(memcmp(&seen, &original, sizeof(original)) == 0);
    original.txpwr_dft = 255;
    assert(__wrap_esp_bt_controller_init(&original) == result && seen.txpwr_dft == 255);
    assert(__wrap_esp_bt_controller_init(NULL) == result && null_calls == 1);
    for(int invalid = -1; invalid <= 16; invalid += 17) {
        assert(__wrap_esp_ble_tx_power_set((esp_ble_power_type_t)255,
            (esp_power_level_t)invalid) == result);
        assert(seen_type == (esp_ble_power_type_t)255 && seen_power == invalid);
    }
    puts("PASS: StickS3 BLE power budget covers controller defaults and runtime requests; SDK errors preserved");
    return 0;
}
