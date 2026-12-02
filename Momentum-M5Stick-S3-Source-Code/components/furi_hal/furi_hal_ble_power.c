/* Board power budget, shared by BLE profiles and applications. Keep the SDK's
 * normal validation/error returns; do not weaken the brownout detector. */
#include <esp_bt.h>
#include <boards/board.h>

esp_err_t __real_esp_bt_controller_init(esp_bt_controller_config_t* cfg);
esp_err_t __real_esp_ble_tx_power_set(
    esp_ble_power_type_t power_type, esp_power_level_t power_level);

static esp_power_level_t board_tx_power(esp_power_level_t requested) {
#ifdef BOARD_BLE_MAX_TX_POWER
    /* Out-of-range inputs must still reach the SDK's argument checks. */
    if(requested >= ESP_PWR_LVL_N24 && requested <= ESP_PWR_LVL_P20 &&
       requested > BOARD_BLE_MAX_TX_POWER) {
        return BOARD_BLE_MAX_TX_POWER;
    }
#endif
    return requested;
}

esp_err_t __wrap_esp_bt_controller_init(esp_bt_controller_config_t* cfg) {
    if(!cfg) return __real_esp_bt_controller_init(cfg);
    esp_bt_controller_config_t bounded = *cfg;
    bounded.txpwr_dft = board_tx_power((esp_power_level_t)cfg->txpwr_dft);
    return __real_esp_bt_controller_init(&bounded);
}

esp_err_t __wrap_esp_ble_tx_power_set(
    esp_ble_power_type_t power_type, esp_power_level_t power_level) {
    return __real_esp_ble_tx_power_set(power_type, board_tx_power(power_level));
}
