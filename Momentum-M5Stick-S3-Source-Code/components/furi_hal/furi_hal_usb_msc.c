#include "furi_hal_usb_msc.h"

#include "sdkconfig.h"

#if CONFIG_IDF_TARGET_ESP32S3 || CONFIG_IDF_TARGET_ESP32S2

#include <furi.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "furi_hal_sd.h"
#include "class/msc/msc.h"
#include "class/msc/msc_device.h"

#define TAG "FuriHalUsbMsc"

static volatile bool s_active = false;
/* Stop waits for any sector I/O before returning the medium to FatFs. */
static StaticSemaphore_t s_io_mutex_storage;
static SemaphoreHandle_t s_io_mutex = NULL;
/* Set to true while the host has locked the medium with SCSI Prevent/Allow
 * Medium Removal (=1). Indicates the host considers the drive mounted and
 * has unflushed cached writes; pulling the medium here corrupts the FS. */
static volatile bool s_removal_locked = false;
/* One-shot: tells the next TEST UNIT READY to fail with UNIT ATTENTION /
 * MEDIUM MAY HAVE CHANGED. This is the SCSI signal that makes a host that
 * has cached "no medium" re-run INQUIRY + READ_CAPACITY and pick up the
 * drive again. Crucial after an unsafe unplug, where macOS otherwise stops
 * polling and the volume never reappears until the next reboot. */
static volatile bool s_signal_medium_change = false;

bool furi_hal_usb_msc_start(void) {
    if(!s_io_mutex) s_io_mutex = xSemaphoreCreateMutexStatic(&s_io_mutex_storage);
    if(!s_io_mutex || xSemaphoreTake(s_io_mutex, portMAX_DELAY) != pdTRUE)
        return false;
    if(s_active) {
        xSemaphoreGive(s_io_mutex);
        return true;
    }

    if(furi_hal_sd_get_card_state() != FuriStatusOk) {
        FURI_LOG_E(TAG, "SD card not initialized — refusing to start MSC");
        xSemaphoreGive(s_io_mutex);
        return false;
    }
    if(furi_hal_sd_is_mounted()) {
        FURI_LOG_E(TAG, "SD still mounted by firmware — release FATFS first");
        xSemaphoreGive(s_io_mutex);
        return false;
    }
    if(!furi_hal_sd_sector_count() || !furi_hal_sd_sector_size()) {
        xSemaphoreGive(s_io_mutex);
        return false;
    }

    s_removal_locked = false;
    /* Arm the unit-attention shot before flipping active. The next host
     * TEST UNIT READY will fail with UNIT ATTENTION / 0x28 / 0x00, forcing
     * the host to re-probe the drive instead of trusting its cached "no
     * medium" state from a previous session. */
    s_signal_medium_change = true;
    s_active = true;
    FURI_LOG_I(
        TAG,
        "MSC started: %" PRIu32 " sectors x %u bytes (arming UNIT_ATTENTION)",
        furi_hal_sd_sector_count(),
        (unsigned)furi_hal_sd_sector_size());
    xSemaphoreGive(s_io_mutex);
    return true;
}

void furi_hal_usb_msc_stop(void) {
    if(!s_io_mutex) return;
    furi_check(xSemaphoreTake(s_io_mutex, portMAX_DELAY) == pdTRUE);
    s_active = false;
    /* Tell the host the medium is gone. The next TEST UNIT READY answers
     * "not ready" with sense NOT_READY/MEDIUM_NOT_PRESENT, which is the
     * signal macOS/Linux/Windows interpret as an ejected USB drive. */
    tud_msc_set_sense(0, SCSI_SENSE_NOT_READY, 0x3A /*MEDIUM NOT PRESENT*/, 0x00);
    s_removal_locked = false;
    xSemaphoreGive(s_io_mutex);
    FURI_LOG_I(TAG, "MSC stopped (sense=NOT_READY/MEDIUM_NOT_PRESENT)");
}

bool furi_hal_usb_msc_is_active(void) {
    return s_active;
}

bool furi_hal_usb_msc_is_removal_locked(void) {
    return s_removal_locked;
}

/* ─────────────────────────────────────────────────────────────────────
 * TinyUSB MSC SCSI callbacks
 *
 * Called from the TinyUSB task whenever the host issues a SCSI command on
 * the MSC interface. We back the LUN with the SD card through furi_hal_sd's
 * raw-sector API (which holds the SPI bus lock for us — important because
 * the SD shares SPI2_HOST with the display on the T-Embed).
 *
 * When s_active is false we reply with "no medium" so the host treats the
 * drive as offline (safe to eject) without disconnecting the whole device.
 * ───────────────────────────────────────────────────────────────────── */

static const char s_vendor_id[] = "Flipper ";
static const char s_product_id[] = "ESP32 SD-Card   ";
static const char s_product_rev[] = "1.0 ";

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8], uint8_t product_id[16], uint8_t product_rev[4]) {
    (void)lun;
    memcpy(vendor_id, s_vendor_id, 8);
    memcpy(product_id, s_product_id, 16);
    memcpy(product_rev, s_product_rev, 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
    (void)lun;
    if(!s_active) {
        /* TinyUSB auto-fills sense = NOT_READY / MEDIUM_NOT_PRESENT (the
         * "stick was unplugged" signal) when we return false here and the
         * sense is otherwise clear. */
        return false;
    }
    if(s_signal_medium_change) {
        /* Once per start(): tell the host the medium just (re)appeared.
         * The host will follow up with REQUEST SENSE, read the UA, and
         * then re-INQUIRY + READ_CAPACITY — which is exactly what we want
         * because the host may have cached "no medium" from before. */
        s_signal_medium_change = false;
        tud_msc_set_sense(
            lun,
            SCSI_SENSE_UNIT_ATTENTION,
            0x28 /*NOT READY TO READY TRANSITION, MEDIUM MAY HAVE CHANGED*/,
            0x00);
        return false;
    }
    return furi_hal_sd_get_card_state() == FuriStatusOk;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t* block_count, uint16_t* block_size) {
    (void)lun;
    if(!s_active) {
        *block_count = 0;
        *block_size = 512;
        return;
    }
    *block_count = furi_hal_sd_sector_count();
    *block_size = furi_hal_sd_sector_size();
    if(*block_size == 0) *block_size = 512;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition, bool start, bool load_eject) {
    (void)lun;
    (void)power_condition;
    (void)start;
    if(load_eject && !start) {
        /* Host requested eject — clear the removal lock so the app can
         * leave cleanly without waiting for a second eject signal. We do
         * NOT call furi_hal_usb_msc_stop() here: that's the app's job once
         * the user presses Back. Otherwise re-mount would happen behind
         * the UI's back. */
        FURI_LOG_I(TAG, "Host ejected the medium");
        s_removal_locked = false;
    }
    return true;
}

bool tud_msc_prevent_allow_medium_removal_cb(
    uint8_t lun,
    uint8_t prohibit_removal,
    uint8_t control) {
    (void)lun;
    (void)control;
    /* The host sends PREVENT(=1) right after mount to "lock" the medium
     * (i.e. flag that there are unflushed buffers in its FS cache). It
     * sends ALLOW(=0) on eject. We use this as the signal of whether it's
     * safe to yank the SD back. */
    s_removal_locked = (prohibit_removal != 0);
    FURI_LOG_I(TAG, "Host %s removal", s_removal_locked ? "PREVENT" : "ALLOW");
    return true;
}

static int32_t msc_transfer(
    uint8_t lun, uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize, bool write) {
    if(!s_io_mutex || xSemaphoreTake(s_io_mutex, portMAX_DELAY) != pdTRUE)
        return -1;

    int32_t result = -1;
    do {
        if(!s_active || lun != 0 || !buffer) break;
        const uint16_t block_size = furi_hal_sd_sector_size();
        const uint32_t blocks = furi_hal_sd_sector_count();
        /* This profile uses a 4096-byte MSC buffer, covering both 512-byte
         * microSD and 4096-byte wear-levelled flash sectors. */
        if(!block_size || offset != 0 || !bufsize || bufsize > INT32_MAX ||
           bufsize % block_size != 0) {
            tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x24, 0);
            break;
        }
        const uint32_t count = bufsize / block_size;
        if(lba >= blocks || count > blocks - lba) {
            tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x21, 0);
            break;
        }
        bool ok = write ? furi_hal_sd_write_sectors_raw(lba, buffer, count) :
                          furi_hal_sd_read_sectors_raw(lba, buffer, count);
        if(!ok) {
            FURI_LOG_E(TAG, "%s failed: lba=%" PRIu32 " count=%" PRIu32,
                write ? "write10" : "read10", lba, count);
            break;
        }
        result = (int32_t)bufsize;
    } while(false);

    xSemaphoreGive(s_io_mutex);
    return result;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void* buffer, uint32_t bufsize) {
    return msc_transfer(lun, lba, offset, buffer, bufsize, false);
}

bool tud_msc_is_writable_cb(uint8_t lun) {
    return lun == 0 && s_active;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset, uint8_t* buffer, uint32_t bufsize) {
    return msc_transfer(lun, lba, offset, buffer, bufsize, true);
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void* buffer, uint16_t bufsize) {
    (void)buffer;
    (void)bufsize;
    /* Both HAL backends finish writes synchronously. A host cache-flush
     * command needs no additional data transfer or deferred flush. */
    if(lun == 0 && scsi_cmd[0] == 0x35 && s_active) return 0;
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0);
    return -1;
}

#else /* !ESP32-S3 / S2 */

bool furi_hal_usb_msc_start(void) {
    return false;
}
void furi_hal_usb_msc_stop(void) {
}
bool furi_hal_usb_msc_is_active(void) {
    return false;
}

#endif
