/* StickS3 native ESP-IDF hardware support.
 * M5PM1/RX8130 register definitions and ES8311 startup are based on M5Stack
 * M5Unified (MIT) and the StickS3 schematic; see licenses/M5Unified-MIT.txt.
 * No Arduino/M5.begin(): it would claim the display and I2S a second time.
 */
#include "boards/board.h"
#include "m5stick_s3_board.h"
#include <driver/gpio.h>
#include <driver/i2c.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#define PM1 0x6e
#define ES8311 0x18
#define RX8130 0x32
#define BUS BOARD_INTERNAL_I2C_PORT
static const char* TAG = "StickS3";
static StaticSemaphore_t bus_mutex_storage;
static SemaphoreHandle_t bus_mutex;
static bool ready, rtc_ready, codec_ready;
static bool boost_requested, speaker_requested;
static bool ir_active, ir_receiving, ir_needs_boost;
static bool external_active, external_needs_boost;
static uint16_t battery_mv, usb_mv;
static bool charging;
static int64_t sampled_at, valid_at;
static unsigned i2c_error_logs;

static bool read_reg(uint8_t address, uint8_t reg, void* data, size_t size) {
    esp_err_t err = ESP_FAIL;
    /* M5PM1 datasheet: the first transaction after I2C idle sleep only wakes
     * the controller and intentionally fails. Retry within its 300 ms window.
     * Its sleep configuration survives ESP resets, including firmware flashing. */
    for(unsigned attempt = 0; attempt < 3; ++attempt) {
        err = i2c_master_write_read_device(BUS, address, &reg, 1, data, size, pdMS_TO_TICKS(30));
        if(err == ESP_OK) {
            if(attempt && address == PM1)
                ESP_LOGI(TAG, "M5PM1 answered after wake retry %u", attempt);
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    if(err != ESP_OK && i2c_error_logs++ < 8)
        ESP_LOGE(TAG, "I2C read address=0x%02x reg=0x%02x size=%u error=%d", address, reg, (unsigned)size, err);
    return err == ESP_OK;
}
static bool write_reg(uint8_t address, uint8_t reg, uint8_t value) {
    uint8_t data[] = {reg, value};
    esp_err_t err = ESP_FAIL;
    for(unsigned attempt = 0; attempt < 3; ++attempt) {
        err = i2c_master_write_to_device(BUS, address, data, sizeof(data), pdMS_TO_TICKS(30));
        if(err == ESP_OK) return true;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    if(err != ESP_OK && i2c_error_logs++ < 8)
        ESP_LOGE(TAG, "I2C write address=0x%02x reg=0x%02x error=%d", address, reg, err);
    return err == ESP_OK;
}
static bool update(uint8_t address, uint8_t reg, uint8_t mask, uint8_t value) {
    uint8_t old;
    return read_reg(address, reg, &old, 1) &&
           write_reg(address, reg, (old & ~mask) | (value & mask));
}
static void set_output(int pin, bool high) {
    gpio_set_level(pin, high); /* Set output latch before enabling driver. */
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
}

void sticks3_board_early_init(void) {
    set_output(BOARD_PIN_SD_CS, true);
    set_output(BOARD_PIN_CC1101_CSN, true);
    set_output(BOARD_PIN_NRF24_CSN, true);
    set_output(BOARD_PIN_NFC_CS, true);
    set_output(BOARD_PIN_NRF24_CE, false);
    set_output(BOARD_PIN_IR_TX, false);
    set_output(BOARD_PIN_LCD_BL, false);
    gpio_set_pull_mode(BOARD_PIN_CC1101_MISO, GPIO_PULLUP_ONLY);
}

bool sticks3_board_init(void) {
    if(bus_mutex) return ready;
    bus_mutex = xSemaphoreCreateMutexStatic(&bus_mutex_storage);
    i2c_config_t cfg = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = BOARD_PIN_INTERNAL_SDA, .scl_io_num = BOARD_PIN_INTERNAL_SCL,
        .sda_pullup_en = GPIO_PULLUP_ENABLE, .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 100000,
    };
    if(i2c_param_config(BUS, &cfg) != ESP_OK ||
       i2c_driver_install(BUS, I2C_MODE_MASTER, 0, 0, 0) != ESP_OK) {
        ESP_LOGE(TAG, "Internal I2C initialization failed");
        return false;
    }
    uint8_t id[4];
    if(!read_reg(PM1, 0x00, id, sizeof(id))) {
        ESP_LOGE(TAG, "M5PM1 did not answer the device-ID read");
        return false;
    }
    ESP_LOGI(TAG, "M5PM1 device ID: %02x %02x %02x %02x", id[0], id[1], id[2], id[3]);
    /* M5Unified also treats these writes as best-effort: older PM1 firmware
     * may not implement newer control registers. Never let an optional WDT
     * register stop the mandatory display rail/amplifier configuration. */
    write_reg(PM1, 0x09, 0x00);
    write_reg(PM1, 0x0a, 0x00);
    update(PM1, 0x11, 0x08, 0); /* amplifier off before any other output changes */
    ready = update(PM1, 0x16, 0xf3, 0) && /* GPIO0/2/3 GPIO functions */
        update(PM1, 0x10, 0x0d, 0x0c) && /* 0 input; 2,3 outputs */
        update(PM1, 0x13, 0x0c, 0) && /* 2,3 push/pull */
        update(PM1, 0x11, 0x0c, 0x04); /* L3B on, PA off */
    if(!ready) {
        ESP_LOGE(TAG, "M5PM1 unavailable: verify that the board is a StickS3");
        return false;
    }
    update(PM1, 0x06, 0x08, 0); /* boost off, as in Bruce */
    vTaskDelay(pdMS_TO_TICKS(100)); /* LCD/audio rail stabilization */
    uint8_t value;
    codec_ready = read_reg(ES8311, 0xfd, &value, 1);
    rtc_ready = update(RX8130, 0x1f, 0x30, 0x30) &&
                write_reg(RX8130, 0x30, 0) && write_reg(RX8130, 0x1e, 0);
    ESP_LOGI(TAG, "M5PM1 ready; ES8311=%d RX8130=%d", codec_ready, rtc_ready);
    return true;
}

static void sample_power(void) {
    if(!ready) return;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    /* Input polls every 4 ms: never perform I2C on every battery-status call. */
    if(!sampled_at || now - sampled_at >= 500000) {
        uint8_t battery[2], usb[2], pins;
        sampled_at = now;
        if(read_reg(PM1, 0x22, battery, 2) && read_reg(PM1, 0x24, usb, 2) &&
           read_reg(PM1, 0x12, &pins, 1)) {
            battery_mv = battery[0] | ((uint16_t)battery[1] << 8);
            usb_mv = usb[0] | ((uint16_t)usb[1] << 8);
            charging = usb_mv > 4400 && !(pins & 1);
            valid_at = now;
        }
    }
    if(now - valid_at > 5000000) { battery_mv = usb_mv = 0; charging = false; }
    xSemaphoreGive(bus_mutex);
}
bool sticks3_power_present(void) { return ready; }
uint16_t sticks3_battery_mv(void) { sample_power(); return battery_mv; }
uint16_t sticks3_usb_mv(void) { sample_power(); return usb_mv; }
bool sticks3_is_charging(void) { sample_power(); return charging; }

static bool pmic_bit(uint8_t reg, uint8_t mask, bool enable) {
    if(!ready) return false;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    bool ok = update(PM1, reg, mask, enable ? mask : 0);
    xSemaphoreGive(bus_mutex);
    return ok;
}
bool sticks3_boost(bool enable) {
    if(!ready) return false;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    const bool effective = enable || (ir_active && ir_needs_boost) ||
        (external_active && external_needs_boost);
    bool ok = update(PM1, 0x06, 0x08, effective ? 0x08 : 0);
    if(ok) boost_requested = enable;
    xSemaphoreGive(bus_mutex);
    return ok;
}
bool sticks3_charge(bool enable) { return pmic_bit(0x06, 0x01, enable); }

bool sticks3_external_power_acquire(void) {
    if(!ready) return false;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    uint8_t power = 0, rail[2];
    bool ok = !external_active && read_reg(PM1, 0x06, &power, 1) &&
        read_reg(PM1, 0x26, rail, sizeof(rail));
    if(ok) {
        uint16_t rail_mv = rail[0] | ((uint16_t)rail[1] << 8);
        bool needs_boost = (power & 8) || rail_mv < 4400;
        if(needs_boost) ok = update(PM1, 0x06, 8, 8);
        if(ok) {
            if(!ir_active) boost_requested = (power & 8) != 0;
            external_needs_boost = needs_boost;
            external_active = true;
        }
    }
    xSemaphoreGive(bus_mutex);
    if(ok) vTaskDelay(pdMS_TO_TICKS(100));
    return ok;
}

bool sticks3_external_power_release(void) {
    if(!ready) return false;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    bool ok = true;
    if(external_active) {
        bool effective = boost_requested || (ir_active && ir_needs_boost);
        ok = update(PM1, 0x06, 8, effective ? 8 : 0);
        if(ok) external_active = external_needs_boost = false;
    }
    xSemaphoreGive(bus_mutex);
    return ok;
}

bool sticks3_ir_acquire(bool receiving) {
    if(!ready) return false;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    uint8_t power = 0, amplifier = 0, rail[2];
    bool ok = !ir_active && read_reg(PM1, 0x06, &power, 1) &&
        read_reg(PM1, 0x26, rail, sizeof(rail));
    if(ok && receiving) ok = read_reg(PM1, 0x11, &amplifier, 1);
    if(ok) {
        const uint16_t rail_mv = rail[0] | ((uint16_t)rail[1] << 8);
        /* Do not drive the shared 5VINOUT rail against an external supply.
         * If it is already powered in input mode, IR can use that supply. */
        const bool needs_boost = (power & 0x08) || rail_mv < 4400;
        if(receiving) ok = update(PM1, 0x11, 0x08, 0);
        if(ok && needs_boost) ok = update(PM1, 0x06, 0x08, 0x08);
        if(ok) {
            if(!external_active) boost_requested = (power & 0x08) != 0;
            if(receiving) speaker_requested = (amplifier & 0x08) != 0;
            ir_needs_boost = needs_boost;
            ir_receiving = receiving;
            ir_active = true;
        } else {
            update(PM1, 0x06, 0x08, power & 0x08);
            if(receiving) update(PM1, 0x11, 0x08, amplifier & 0x08);
        }
    }
    xSemaphoreGive(bus_mutex);
    if(ok) vTaskDelay(pdMS_TO_TICKS(100)); /* Supply / receiver settling, as in M5Stack's IR example. */
    return ok;
}

bool sticks3_ir_release(void) {
    if(!ready) return false;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    bool ok = true;
    if(ir_active) {
        const bool was_receiving = ir_receiving;
        ir_active = ir_receiving = ir_needs_boost = false;
        bool effective = boost_requested || (external_active && external_needs_boost);
        ok = update(PM1, 0x06, 0x08, effective ? 0x08 : 0);
        if(was_receiving)
            ok = update(PM1, 0x11, 0x08, speaker_requested ? 0x08 : 0) && ok;
    }
    xSemaphoreGive(bus_mutex);
    return ok;
}
bool sticks3_power_off(void) {
    if(!ready) return false;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    bool ok = write_reg(PM1, 0x0c, 0xa1);
    xSemaphoreGive(bus_mutex);
    return ok;
}

bool sticks3_speaker(bool enable) {
    if(!ready || !codec_ready) return false;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    bool ok = true;
    if(enable) {
        /* BCLK-derived clocks, standard 16-bit stereo I2S, 0 dB DAC gain.
         * Same startup values as M5Unified/Bruce; volume is applied in PCM. */
        const uint8_t init[][2] = {
            {0x00,0x80}, {0x01,0xb5}, {0x02,0x18}, {0x0d,0x01},
            {0x12,0x00}, {0x13,0x10}, {0x32,0xbf}, {0x37,0x08},
        };
        for(size_t i = 0; i < sizeof(init)/sizeof(init[0]) && ok; ++i)
            ok = write_reg(ES8311, init[i][0], init[i][1]);
        if(ok) ok = update(PM1, 0x11, 0x08, ir_receiving ? 0 : 0x08);
        if(!ok) update(PM1, 0x11, 0x08, 0);
    } else {
        ok = update(PM1, 0x11, 0x08, 0);
        ok = write_reg(ES8311, 0x00, 0) && ok;
    }
    speaker_requested = enable && ok;
    xSemaphoreGive(bus_mutex);
    return ok;
}

static bool bcd(uint8_t x) { return (x & 15) <= 9 && (x >> 4) <= 9; }
static uint8_t from_bcd(uint8_t x) { return (x >> 4) * 10 + (x & 15); }
static uint8_t to_bcd(uint8_t x) { return ((x / 10) << 4) | (x % 10); }

bool sticks3_rtc_read(DateTime* dt) {
    if(!rtc_ready || !dt) return false;
    uint8_t data[7], flag;
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    bool ok = read_reg(RX8130, 0x1d, &flag, 1) && !(flag & 0x80) &&
              read_reg(RX8130, 0x10, data, sizeof(data));
    xSemaphoreGive(bus_mutex);
    if(!ok) return false;
    data[0] &= 0x7f; data[1] &= 0x7f; data[2] &= 0x3f;
    data[4] &= 0x3f; data[5] &= 0x1f;
    for(size_t i = 0; i < 7; ++i) if(i != 3 && !bcd(data[i])) return false;
    if(!data[3] || data[3] > 0x40 || (data[3] & (data[3] - 1))) return false;
    DateTime value = {
        .second = from_bcd(data[0]), .minute = from_bcd(data[1]),
        .hour = from_bcd(data[2]), .day = from_bcd(data[4]),
        .month = from_bcd(data[5]), .year = 2000 + from_bcd(data[6]),
    };
    if(value.second > 59 || value.minute > 59 || value.hour > 23 ||
       value.month < 1 || value.month > 12 || value.day < 1 ||
       value.day > datetime_get_days_per_month(datetime_is_leap_year(value.year), value.month)) return false;
    unsigned weekday = 0;
    while(!(data[3] & (1U << weekday))) ++weekday;
    value.weekday = (weekday + 6) % 7 + 1;
    *dt = value;
    return true;
}

bool sticks3_rtc_write(const DateTime* dt) {
    if(!rtc_ready || !dt || dt->year < 2000 || dt->year > 2099 ||
       dt->month < 1 || dt->month > 12 || dt->weekday < 1 || dt->weekday > 7 ||
       dt->hour > 23 || dt->minute > 59 || dt->second > 59 || dt->day < 1 ||
       dt->day > datetime_get_days_per_month(datetime_is_leap_year(dt->year), dt->month)) return false;
    uint8_t data[] = {0x10, to_bcd(dt->second), to_bcd(dt->minute), to_bcd(dt->hour),
        1U << (dt->weekday % 7), to_bcd(dt->day), to_bcd(dt->month), to_bcd(dt->year % 100)};
    xSemaphoreTake(bus_mutex, portMAX_DELAY);
    bool ok = i2c_master_write_to_device(BUS, RX8130, data, sizeof(data), pdMS_TO_TICKS(30)) == ESP_OK;
    if(ok) ok = write_reg(RX8130, 0x1d, 0x3f); /* clear voltage-low flags after setting valid time */
    xSemaphoreGive(bus_mutex);
    return ok;
}
