#include "furi_hal.h"
#include "boards/board.h"
#include "m5stick_s3_board.h"
#include <furi_hal_gpio.h>
#include <esp_log.h>
#include <nvs_flash.h>
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP32S3 || CONFIG_IDF_TARGET_ESP32S2
#include "furi_hal_u2f_random.h"
#endif

static const char* TAG = "FuriHal";
#ifdef MOMENTUM_BOOT_DIAGNOSTICS
#include <esp_rom_sys.h>
#define HAL_STAGE(name) esp_rom_printf("[HAL] %s\r\n", name)
#else
#define HAL_STAGE(name) ((void)0)
#endif

void furi_hal_init_early(void) {
    furi_hal_cortex_init_early();
#if BOARD_M5STICK_S3
    sticks3_board_early_init();
#endif

#ifdef BOARD_PIN_PWR_EN
    /* Power-enable must be set early — powers CC1101, BQ27220 fuel gauge, WS2812 */
    static const GpioPin pwr_en = {.port = NULL, .pin = BOARD_PIN_PWR_EN};
    furi_hal_gpio_init_simple(&pwr_en, GpioModeOutputPushPull);
    furi_hal_gpio_write(&pwr_en, true);
    ESP_LOGI(TAG, "PWR_EN GPIO%d set HIGH", BOARD_PIN_PWR_EN);
#endif

#ifdef BOARD_PIN_NRF24_CSN
    /* T-Embed Plus shares SPI2 between CC1101 and NRF24. Drive NRF24 CSN HIGH
     * (deselected) and CE LOW (standby) at boot, before any CC1101 SPI traffic.
     * Without this, NRF24 sees CC1101 traffic and corrupts the bus, manifesting
     * as a stuck ~312 MHz reading in the Frequency Analyzer and total RX failure. */
    static const GpioPin nrf24_csn = {.port = NULL, .pin = BOARD_PIN_NRF24_CSN};
    furi_hal_gpio_init_simple(&nrf24_csn, GpioModeOutputPushPull);
    furi_hal_gpio_write(&nrf24_csn, true);
    ESP_LOGI(TAG, "NRF24_CSN GPIO%d set HIGH (deselect)", BOARD_PIN_NRF24_CSN);
#endif

#ifdef BOARD_PIN_NRF24_CE
    static const GpioPin nrf24_ce = {.port = NULL, .pin = BOARD_PIN_NRF24_CE};
    furi_hal_gpio_init_simple(&nrf24_ce, GpioModeOutputPushPull);
    furi_hal_gpio_write(&nrf24_ce, false);
    ESP_LOGI(TAG, "NRF24_CE GPIO%d set LOW (standby)", BOARD_PIN_NRF24_CE);
#endif

    ESP_LOGI(TAG, "Early init complete");
}

void furi_hal_deinit_early(void) {
}

void furi_hal_init(void) {
    HAL_STAGE("NVS");
    /* NVS is required by WiFi and BLE — init once at boot */
    esp_err_t nvs_err = nvs_flash_init();
    if(nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        /* NVS now also holds the U2F identity. Never erase it implicitly on
         * an init error: replacing keys would strand registered accounts. */
        ESP_LOGE(TAG, "NVS init failed (%d); stored identity preserved", nvs_err);
    }

    HAL_STAGE("RTC");
    furi_hal_rtc_init();
    furi_hal_version_init();
    furi_hal_info_init();
#if CONFIG_IDF_TARGET_ESP32S3 || CONFIG_IDF_TARGET_ESP32S2
    furi_hal_u2f_random_init();
#endif
    HAL_STAGE("Power");
    furi_hal_power_init();
#if BOARD_M5STICK_S3
    if(!sticks3_power_present()) {
        /* Do not start I2S, radios or desktop against an unconfigured power
         * controller. Keep native USB recovery alive, without a reboot loop. */
        ESP_LOGE(TAG, "Power initialization failed; peripherals remain stopped, USB recovery available");
        for(;;) furi_delay_ms(1000);
    }
#endif
    HAL_STAGE("Crypto");
    furi_hal_crypto_init();
    HAL_STAGE("SubGHz");
    furi_hal_subghz_init();
    HAL_STAGE("USB");
    furi_hal_usb_init();
    furi_hal_light_init();
    HAL_STAGE("Display");
    furi_hal_display_init();
    HAL_STAGE("Speaker");
    furi_hal_speaker_init();
    HAL_STAGE("NFC");
    furi_hal_nfc_init();
    HAL_STAGE("Complete");
    ESP_LOGI(TAG, "Init complete");
}
