/* Compile the actual SPI HAL; simulate delayed SO readiness and bus failures. */
#include <furi.h>
#include <driver/spi_master.h>
#include "furi_hal_spi.h"
#include "furi_hal_spi_bus.h"
#include <stdio.h>
#include <string.h>

const GpioPin gpio_ext_pa6 = {.pin = 4}, gpio_ext_pa7 = {.pin = 6};
const GpioPin gpio_ext_pb3 = {.pin = 5}, gpio_ext_pa4 = {.pin = 2};
const GpioPin gpio_nrf24_cs = {.pin = 8};
static FuriMutex mutex;
static unsigned now_us, ready_at, calls, selections, deselections;
static bool cs_high = true, absent, fail_transmit, sdk_owned, fail_acquire;
FuriMutex* furi_mutex_alloc(int type) { (void)type; return &mutex; }
int furi_mutex_acquire(FuriMutex* m, uint32_t timeout) { (void)m; (void)timeout; return FuriStatusOk; }
int furi_mutex_release(FuriMutex* m) { (void)m; return FuriStatusOk; }
void furi_hal_spi_bus_init(void) {}
void furi_hal_spi_bus_lock(void) {}
void furi_hal_spi_bus_unlock(void) {}
void furi_hal_power_insomnia_enter(void) {}
void furi_hal_power_insomnia_exit(void) {}
void esp_rom_delay_us(unsigned duration) { now_us += duration; }
void furi_hal_gpio_init_simple(const GpioPin* pin, GpioMode mode) { (void)pin; (void)mode; }
void furi_hal_gpio_write(const GpioPin* pin, bool high) {
    assert(pin->pin == 2);
    if(high) ++deselections;
    else { assert(sdk_owned); ++selections; }
    if(cs_high && !high) ready_at = now_us + 150; /* oscillator wake-up */
    cs_high = high;
}
bool furi_hal_gpio_read(const GpioPin* pin) {
    assert(pin->pin == 4 && !cs_high);
    return absent || now_us < ready_at;
}
int spi_bus_initialize(int host, const spi_bus_config_t* cfg, int dma) {
    (void)host; (void)dma;
    assert(cfg->mosi_io_num == 6 && cfg->miso_io_num == 4 && cfg->sclk_io_num == 5);
    return ESP_OK;
}
int spi_bus_add_device(int host, const spi_device_interface_config_t* cfg, spi_device_handle_t* device) {
    (void)host;
    assert(cfg->spics_io_num == -1 && cfg->mode == 0);
    *device = &calls;
    return ESP_OK;
}
int spi_bus_remove_device(spi_device_handle_t device) { (void)device; return ESP_OK; }
int spi_device_acquire_bus(spi_device_handle_t device, uint32_t wait) {
    (void)device; (void)wait; assert(cs_high && !sdk_owned);
    if(fail_acquire) return ESP_FAIL;
    sdk_owned = true; return ESP_OK;
}
void spi_device_release_bus(spi_device_handle_t device) {
    (void)device; assert(sdk_owned && cs_high); sdk_owned = false;
}
int spi_device_polling_transmit(spi_device_handle_t device, spi_transaction_t* tr) {
    (void)device;
    assert(sdk_owned && !cs_high && now_us >= ready_at);
    ++calls;
    if(tr->length == 8 && ((const uint8_t*)tr->tx_buffer)[0] == 0x30) ready_at = now_us + 20;
    if(tr->rx_buffer) memset(tr->rx_buffer, 0x14, tr->length / 8);
    return fail_transmit ? ESP_FAIL : ESP_OK;
}
const char* esp_err_to_name(int error) { (void)error; return "error"; }
int main(void) {
    FuriHalSpiBusHandle* radio = &furi_hal_spi_bus_handle_subghz;
    furi_hal_spi_acquire(radio);
    uint8_t command = 0x3d, reply = 0;
    assert(furi_hal_spi_bus_trx(radio, &command, &reply, 1, 100));
    assert(cs_high && !sdk_owned && reply == 0x14 && now_us >= 150);
    unsigned previous_calls = calls, before = now_us;
    command = 0x30;
    assert(furi_hal_spi_bus_trx(radio, &command, &reply, 1, 100));
    assert(cs_high && calls == previous_calls + 1 && now_us - before >= 230);
    assert(now_us >= ready_at); /* SRES must complete before CS goes high. */
    absent = true; before = now_us; previous_calls = calls;
    assert(!furi_hal_spi_bus_trx(radio, &command, &reply, 1, 100));
    assert(cs_high && reply == 0 && calls == previous_calls && now_us - before < 5100);
    absent = false; fail_transmit = true;
    assert(!furi_hal_spi_bus_trx(radio, &command, &reply, 1, 100) && cs_high);
    fail_transmit = false;
    fail_acquire = true;
    assert(!furi_hal_spi_bus_trx(radio, &command, &reply, 1, 100) && cs_high && !sdk_owned);
    fail_acquire = false;
    furi_hal_spi_bus_handle_deinit(radio);
    assert(!furi_hal_spi_bus_trx(radio, &command, &reply, 1, 100));
    assert(cs_high && selections > 0 && deselections > 0);
    furi_hal_spi_release(radio);
    puts("CC1101: wake/reset readiness, missing module and SPI failures pass");
}
