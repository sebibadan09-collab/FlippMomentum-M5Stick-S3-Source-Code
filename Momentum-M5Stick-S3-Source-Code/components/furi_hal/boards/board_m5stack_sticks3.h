/** M5Stack StickS3 (ESP32-S3-PICO-1-N8R8).
 * Internal pins: M5Stack StickS3 schematic; expansion: Bruce 1.16.1 StickS3.
 * CC1101, nRF24, SD and PN532 are OPTIONAL EXTERNAL devices, not onboard.
 */
#pragma once

#define BOARD_NAME "M5Stack StickS3"
#define BOARD_ID "m5stick-s3"
#define BOARD_TARGET "esp32s3"
#define BOARD_M5STICK_S3 1
#define BOARD_FLASH_SIZE_BYTES (8U * 1024U * 1024U)
/* A +20 dBm BLE request caused a captured brownout on the test StickS3.
 * Keep controller defaults and runtime requests within this board's budget. */
#define BOARD_BLE_MAX_TX_POWER ESP_PWR_LVL_P3
#define BOARD_BLE_MAX_TX_POWER_DBM 3

#define BOARD_PIN_BUTTON_BOOT 11 /* front A, not the ROM BOOT pin */
#define BOARD_PIN_BUTTON_KEY 12  /* side B */
#define BOARD_PIN_BATTERY_ADC UINT16_MAX /* voltage is measured by M5PM1 */

#define BOARD_PIN_LCD_MOSI 39
#define BOARD_PIN_LCD_SCLK 40
#define BOARD_PIN_LCD_DC 45
#define BOARD_PIN_LCD_CS 41
#define BOARD_PIN_LCD_RST 21
#define BOARD_PIN_LCD_BL 38
#define BOARD_LCD_H_RES 240
#define BOARD_LCD_V_RES 135
/* Dedicated LCD bus. External modules have a separate host and wiring. */
#define BOARD_LCD_SPI_HOST SPI2_HOST
#define BOARD_LCD_MISO -1
#define BOARD_LCD_SPI_FREQ_HZ (40 * 1000 * 1000)
#define BOARD_LCD_CMD_BITS 8
#define BOARD_LCD_PARAM_BITS 8
#define BOARD_LCD_SWAP_XY true
#define BOARD_LCD_MIRROR_X false
#define BOARD_LCD_MIRROR_Y true
#define BOARD_LCD_INVERT_COLOR true
/* ST7789 rotation 3 uses the controller's 52-pixel column offset. */
#define BOARD_LCD_GAP_X 40
#define BOARD_LCD_GAP_Y 52
#define BOARD_LCD_BL_ACTIVE_LOW false
#define BOARD_LCD_COLOR_ORDER_BGR false
#define BOARD_LCD_FG_COLOR 0xA0FD
#define BOARD_LCD_FG_COLOR_RB 0x5F03
#define BOARD_LCD_BG_COLOR 0x0000

/* Bruce expansion SPI. All CS lines must be inactive before bus startup. */
#define BOARD_CC1101_SPI_SHARED 1
#define BOARD_CC1101_SPI_HOST SPI3_HOST
#define BOARD_PIN_CC1101_SCK 5
#define BOARD_PIN_CC1101_MISO 4
#define BOARD_PIN_CC1101_MOSI 6
#define BOARD_PIN_CC1101_CSN 2
#define BOARD_PIN_CC1101_GDO0 3
#define BOARD_PIN_CC1101_GDO2 UINT16_MAX
#define BOARD_PIN_CC1101_SW0 UINT16_MAX
#define BOARD_PIN_CC1101_SW1 UINT16_MAX
#define BOARD_PIN_NRF24_SCK 5
#define BOARD_PIN_NRF24_MISO 4
#define BOARD_PIN_NRF24_MOSI 6
#define BOARD_PIN_NRF24_CSN 8
#define BOARD_PIN_NRF24_CE 1
#define BOARD_SD_SPI_HOST SPI3_HOST
#define BOARD_PIN_SD_SCLK 5
#define BOARD_PIN_SD_MISO 4
#define BOARD_PIN_SD_MOSI 6
#define BOARD_PIN_SD_CS 7
#define BOARD_NFC_SPI 1
#define BOARD_PIN_NFC_CS 43
#define BOARD_NFC_SPI_HOST SPI3_HOST
#define BOARD_NFC_I2C_PORT I2C_NUM_1
/* PN532 I2C on the Hat2 header: G0 (pin 5, GPIO0) = SDA, G1 (pin 7, GPIO1) = SCL,
 * supply from EXT_5V (pin 3) and GND (pin 1). GPIO0 is the ROM boot strap pin:
 * the I2C idle level (high) is safe, never hold SDA low while resetting.
 * GPIO1 is shared with nRF24 CE and external IR TX: do not use them together. */
#define BOARD_PIN_NFC_SDA 0
#define BOARD_PIN_NFC_SCL 1

/* Built-in PMIC, codec, RTC and IMU share the INTERNAL I2C bus. */
#define BOARD_INTERNAL_I2C_PORT I2C_NUM_0
#define BOARD_PIN_INTERNAL_SDA 47
#define BOARD_PIN_INTERNAL_SCL 48
/* Grove I2C is separate from the internal bus. */
#define BOARD_PIN_QWIIC_SDA 9
#define BOARD_PIN_QWIIC_SCL 10
#define BOARD_PIN_IR_TX 46
#define BOARD_PIN_IR_RX 42
#define BOARD_PIN_IR_EXT_TX 1
#define BOARD_PIN_IR_EXT_RX 44
/* Measured idle interference contained only short (<300 us) marks. Apply this
 * to undecoded automatic learning; decoded protocols / explicit RAW stay intact. */
#define BOARD_IR_RX_RAW_MIN_MARK_US 300U
#define BOARD_PIN_SPEAKER_MCLK 18
#define BOARD_PIN_SPEAKER_BCLK 17
#define BOARD_PIN_SPEAKER_WCLK 15
#define BOARD_PIN_SPEAKER_DOUT 14
/* M5Stack recommends staying below 75% output on the 250 mAh battery. */
#define BOARD_SPEAKER_MAX_AMPLITUDE 0.70f
#define BOARD_PIN_MIC_DATA 16
#define BOARD_PIN_MIC_CLK 17

#define BOARD_PIN_TOUCH_SCL UINT16_MAX
#define BOARD_PIN_TOUCH_SDA UINT16_MAX
#define BOARD_PIN_TOUCH_RST UINT16_MAX
#define BOARD_PIN_TOUCH_INT UINT16_MAX
#define BOARD_TOUCH_I2C_ADDR 0
#define BOARD_TOUCH_I2C_PORT I2C_NUM_1
#define BOARD_TOUCH_I2C_FREQ_HZ 0
#define BOARD_TOUCH_I2C_TIMEOUT 0

#define BOARD_HAS_TOUCH 0
#define BOARD_HAS_ENCODER 0
#define BOARD_HAS_SD_CARD 0
#define BOARD_STORAGE_INTERNAL_FLASH 1
#define BOARD_HAS_BLE 1
#define BOARD_HAS_RGB_LED 0
#define BOARD_HAS_VIBRO 0
#define BOARD_HAS_SPEAKER 1
#define BOARD_HAS_IR 1
#define BOARD_HAS_IBUTTON 0
#define BOARD_HAS_RFID 1 /* external RDM6300 (125 kHz, read-only, UART) */
/* RDM6300: its TX goes to GPIO44 (Hat2 pin 12, G44); VCC to EXT_5V (pin 3), GND to
 * pin 1. The module is receive-only, so no ESP32 TX pin is used. */
#define BOARD_PIN_RFID_RX 44
#define BOARD_PIN_RFID_TX (-1)
#define BOARD_RFID_UART_NUM 1
#define BOARD_HAS_NFC 1 /* external PN532, I2C (default) or SPI */
#define BOARD_HAS_SUBGHZ 1 /* external CC1101 */
#define BOARD_HAS_NRF24 1 /* external */
/* No PDM microphone: the onboard microphone is connected through ES8311. */
#define BOARD_HAS_MIC 0
#define FURI_HAL_POWER_VIRTUAL_CAPACITY_MAH 250U
#define HIGH_DRAIN_CURRENT_THRESHOLD (-200)
/* Legacy HAL objects remain link-compatible; BQ drivers are never initialized
 * on this board. The active power driver is M5PM1. */
#define BQ27220_ADDR 0x55
#define BQ_I2C_PORT BOARD_INTERNAL_I2C_PORT
#define BQ_I2C_SDA BOARD_PIN_INTERNAL_SDA
#define BQ_I2C_SCL BOARD_PIN_INTERNAL_SCL
#define BQ25896_CHARGE_LIMIT 128
