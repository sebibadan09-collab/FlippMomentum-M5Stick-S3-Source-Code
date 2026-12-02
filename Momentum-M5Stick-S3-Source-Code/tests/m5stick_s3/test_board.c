/* Actual native board driver, simulated I2C/GPIO. No physical bus activity. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "sticks3_fake_hal.h"
#include "m5stick_s3_board.h"

static uint8_t registers[128][256];
static int pins[49];
static bool fail, fail_codec, fail_optional, sleeping, fail_ir_enable;
static unsigned reads;
static int64_t now_us = 1000000;
static bool held;
int gpio_set_level(int pin, int level) { assert(pin >= 0 && pin < 49); pins[pin] = level; return ESP_OK; }
int gpio_set_direction(int pin, int mode) { (void)pin; (void)mode; return ESP_OK; }
int gpio_set_pull_mode(int pin, int pull) { (void)pin; (void)pull; return ESP_OK; }
int i2c_param_config(int bus, const i2c_config_t* c) {
    assert(bus == 0 && c->sda_io_num == 47 && c->scl_io_num == 48); return ESP_OK;
}
int i2c_driver_install(int bus, int mode, int rx, int tx, int flags) {
    (void)mode; (void)rx; (void)tx; (void)flags; assert(bus == 0); return ESP_OK;
}
int i2c_master_write_read_device(int bus, uint8_t address, const uint8_t* reg, size_t write_len,
                               void* data, size_t len, TickType_t timeout) {
    assert(bus == 0 && address < 128 && write_len == 1 && *reg + len <= 256 && timeout <= 30);
    ++reads;
    if(address == 0x6e && sleeping) { sleeping = false; return ESP_FAIL; }
    if(fail) return ESP_FAIL;
    memcpy(data, registers[address] + *reg, len); return ESP_OK;
}
int i2c_master_write_to_device(int bus, uint8_t address, const uint8_t* data, size_t len, TickType_t timeout) {
    assert(bus == 0 && address < 128 && len >= 2 && data[0] + len - 1 <= 256 && timeout <= 30);
    if(fail || (fail_codec && address == 0x18 && data[0] == 0x32) ||
       (fail_ir_enable && address == 0x6e && data[0] == 6 && (data[1] & 8)) ||
       (fail_optional && address == 0x6e && (data[0] == 9 || data[0] == 10))) return ESP_FAIL;
    memcpy(registers[address] + data[0], data + 1, len - 1); return ESP_OK;
}
SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t* storage) { return storage; }
int xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t timeout) {
    (void)mutex; (void)timeout; assert(!held); held = true; return 1;
}
int xSemaphoreGive(SemaphoreHandle_t mutex) { (void)mutex; assert(held); held = false; return 1; }
void vTaskDelay(TickType_t ticks) { now_us += (int64_t)ticks * 1000; }
int64_t esp_timer_get_time(void) { return now_us; }
bool datetime_is_leap_year(uint16_t year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }
uint8_t datetime_get_days_per_month(bool leap, uint8_t month) {
    const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    assert(month >= 1 && month <= 12); return days[month - 1] + (month == 2 && leap);
}
static void millivolts(uint8_t reg, uint16_t mv) {
    registers[0x6e][reg] = mv & 255; registers[0x6e][reg + 1] = mv >> 8;
}

static void test_infrared_power(void) {
    assert(sticks3_boost(false) && sticks3_speaker(false));
    millivolts(0x26, 0);
    assert(sticks3_ir_acquire(false) && (registers[0x6e][6] & 8));
    assert(!sticks3_ir_acquire(true)); /* A second owner cannot alter the first. */
    assert(sticks3_boost(false) && (registers[0x6e][6] & 8));
    assert(sticks3_ir_release() && !(registers[0x6e][6] & 8));
    assert(sticks3_ir_release());

    assert(sticks3_boost(true) && sticks3_ir_acquire(false));
    assert(sticks3_ir_release() && (registers[0x6e][6] & 8));
    assert(sticks3_boost(false));
    assert(sticks3_ir_acquire(false) && sticks3_boost(true));
    assert(sticks3_ir_release() && (registers[0x6e][6] & 8));
    assert(sticks3_boost(false));

    assert(sticks3_speaker(true));
    assert(sticks3_ir_acquire(true));
    assert(!(registers[0x6e][0x11] & 8) && (registers[0x6e][0x11] & 4));
    assert(sticks3_speaker(true) && !(registers[0x6e][0x11] & 8));
    assert(sticks3_ir_release() && (registers[0x6e][0x11] & 8));
    assert(sticks3_ir_acquire(true) && sticks3_speaker(false));
    assert(sticks3_ir_release() && !(registers[0x6e][0x11] & 8));
    assert(sticks3_ir_acquire(true) && sticks3_speaker(true));
    assert(!(registers[0x6e][0x11] & 8));
    assert(sticks3_ir_release() && (registers[0x6e][0x11] & 8));
    assert(sticks3_speaker(false));

    /* External 5V input powers IR without switching the shared rail to output. */
    millivolts(0x26, 5000);
    assert(sticks3_ir_acquire(false) && !(registers[0x6e][6] & 8));
    assert(sticks3_ir_release() && !(registers[0x6e][6] & 8));
    assert(sticks3_speaker(true) && sticks3_ir_acquire(true));
    assert(!(registers[0x6e][6] & 8) && !(registers[0x6e][0x11] & 8));
    assert(sticks3_ir_release() && (registers[0x6e][0x11] & 8));
    millivolts(0x26, 0);

    fail = true;
    assert(!sticks3_ir_acquire(true));
    fail = false;
    fail_ir_enable = true;
    assert(!sticks3_ir_acquire(true));
    assert((registers[0x6e][0x11] & 8) && !(registers[0x6e][6] & 8));
    fail_ir_enable = false;
    assert(sticks3_ir_acquire(true) && sticks3_ir_release());
    assert(sticks3_speaker(false));
    assert(registers[0x6e][6] & 1); /* Charging remains enabled. */
    assert(!held);
}

static void test_shared_grove_ir_power(void) {
    millivolts(0x26, 0);
    assert(sticks3_boost(false));
    assert(sticks3_external_power_acquire());
    assert(!sticks3_external_power_acquire());
    assert(sticks3_ir_acquire(false));
    assert(sticks3_boost(false) && (registers[0x6e][6] & 8));
    assert(sticks3_external_power_release() && (registers[0x6e][6] & 8));
    assert(sticks3_ir_release() && !(registers[0x6e][6] & 8));
    assert(sticks3_ir_acquire(false) && sticks3_external_power_acquire());
    assert(sticks3_ir_release() && (registers[0x6e][6] & 8));
    assert(sticks3_external_power_release() && !(registers[0x6e][6] & 8));
    millivolts(0x26, 5000);
    assert(sticks3_external_power_acquire() && !(registers[0x6e][6] & 8));
    assert(sticks3_external_power_release() && !(registers[0x6e][6] & 8));
    millivolts(0x26, 0);
}

int main(int argc, char** argv) {
    memset(pins, -1, sizeof(pins));
    sticks3_board_early_init();
    assert(pins[2] == 1 && pins[7] == 1 && pins[8] == 1 && pins[43] == 1);
    assert(pins[1] == 0 && pins[46] == 0 && pins[38] == 0);
    assert(pins[19] == -1 && pins[20] == -1); /* USB pins untouched */
    fail = argc > 1 && strcmp(argv[1], "--missing") == 0;
    fail_optional = argc > 1 && strcmp(argv[1], "--legacy-pmic") == 0;
    sleeping = argc > 1 && strcmp(argv[1], "--sleeping-pmic") == 0;
    if(fail) {
        assert(!sticks3_board_init() && !sticks3_power_present());
        assert(!sticks3_power_off() && !sticks3_speaker(true));
        assert(!sticks3_ir_acquire(false) && !sticks3_ir_acquire(true) && !sticks3_ir_release());
        puts("PASS: absent PMIC fails without asserting or powering an amplifier");
        return 0;
    }
    registers[0x6e][0x16] = 0xff;
    registers[0x6e][0x06] = 0x0f;
    assert(sticks3_board_init());
    assert(registers[0x6e][0x16] == 0x0c); /* preserve GPIO1 function */
    assert((registers[0x6e][0x10] & 0x0d) == 0x0c);
    assert((registers[0x6e][0x11] & 0x0c) == 4);
    assert((registers[0x6e][0x06] & 0x08) == 0);
    millivolts(0x22, 3890); millivolts(0x24, 5000);
    assert(sticks3_battery_mv() == 3890 && sticks3_usb_mv() == 5000 && sticks3_is_charging());
    unsigned before = reads;
    for(unsigned i = 0; i < 1000; ++i) assert(sticks3_battery_mv() == 3890);
    assert(reads == before); /* 4 ms input loop cannot hammer I2C */
    millivolts(0x24, 0); now_us += 600000;
    assert(sticks3_usb_mv() == 0 && !sticks3_is_charging());
    fail = true; now_us += 6000000;
    assert(sticks3_battery_mv() == 0); fail = false;
    assert(sticks3_boost(true) && (registers[0x6e][6] & 8));
    assert(sticks3_boost(false) && !(registers[0x6e][6] & 8));
    assert(sticks3_charge(false) && !(registers[0x6e][6] & 1));
    assert(sticks3_charge(true) && (registers[0x6e][6] & 1));
    assert(sticks3_speaker(true) && (registers[0x6e][0x11] & 8));
    assert(registers[0x18][0x32] == 0xbf);
    assert(sticks3_speaker(false) && !(registers[0x6e][0x11] & 8));
    fail_codec = true;
    assert(!sticks3_speaker(true) && !(registers[0x6e][0x11] & 8));
    fail_codec = false;
    test_infrared_power();
    test_shared_grove_ir_power();
    DateTime input = {.year=2026,.month=10,.day=27,.weekday=2,.hour=19,.minute=35,.second=42};
    assert(sticks3_rtc_write(&input));
    assert(registers[0x32][0x13] == 4 && registers[0x32][0x16] == 0x26);
    DateTime output = {0};
    assert(sticks3_rtc_read(&output));
    assert(output.year == input.year && output.month == input.month && output.day == input.day &&
           output.weekday == input.weekday && output.hour == input.hour &&
           output.minute == input.minute && output.second == input.second);
    registers[0x32][0x10] = 0x6a; assert(!sticks3_rtc_read(&output));
    sticks3_rtc_write(&input); registers[0x32][0x13] = 0; assert(!sticks3_rtc_read(&output));
    sticks3_rtc_write(&input); registers[0x32][0x1d] = 0x80; assert(!sticks3_rtc_read(&output));
    input.month = 2; input.day = 30; assert(!sticks3_rtc_write(&input));
    input.year = 2024; input.day = 29; assert(sticks3_rtc_write(&input));
    assert(sticks3_rtc_read(&output) && output.day == 29);
    assert(sticks3_power_off() && registers[0x6e][0x0c] == 0xa1);
    assert(!held);
    puts("PASS: PMIC GPIOs, battery cache, IR TX/RX power and audio arbitration, external 5V, failure recovery and RX8130 RTC");
    return 0;
}
