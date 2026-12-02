/* Select a readable SPI microSD at boot, otherwise use onboard FAT.
 * Keep the backend fixed until reboot, including during USB mass storage. */
#include "furi_hal_sd.h"
#include "boards/board.h"
#include "../fatfs.h"
#include <diskio_wl.h>
#include <esp_partition.h>
#include <esp_log.h>
#include <wear_levelling.h>
#include <string.h>

static const char* TAG = "InternalStorage";
static wl_handle_t flash_handle = WL_INVALID_HANDLE;
static bool initialized;
#define DRIVE "0:"

#if BOARD_M5STICK_S3
FuriStatus sticks3_card_init(bool power_reset);
FuriStatus sticks3_card_get_card_state(void);
FuriStatus sticks3_card_info(FuriHalSdInfo* info);
bool sticks3_card_mount(void);
bool sticks3_card_unmount(void);
bool sticks3_card_release_fatfs(void);
uint16_t sticks3_card_sector_size(void);
uint32_t sticks3_card_sector_count(void);
bool sticks3_card_read_sectors_raw(uint32_t sector, void* buf, uint32_t count);
bool sticks3_card_write_sectors_raw(uint32_t sector, const void* buf, uint32_t count);

static bool storage_selected;
static bool use_card;
#endif

void furi_hal_sd_presence_init(void) {}

bool furi_hal_sd_is_present(void) {
#if BOARD_M5STICK_S3
    if(use_card) return true; /* Adapter has no card-detect line. */
#endif
    return esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_DATA_FAT, "storage") != NULL;
}

FuriStatus furi_hal_sd_init(bool power_reset) {
    UNUSED(power_reset);
#if BOARD_M5STICK_S3
    if(!storage_selected) {
        use_card = sticks3_card_mount() && fatfs_object.fs_type != 0;
        if(!use_card) sticks3_card_unmount();
        storage_selected = true;
    }
    if(use_card) return sticks3_card_init(power_reset);
#endif
    if(initialized) return FuriStatusOk;
    const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_DATA_FAT, "storage");
    if(!part) return FuriStatusError;
    esp_err_t err = wl_mount(part, &flash_handle);
    if(err == ESP_OK) err = ff_diskio_register_wl_partition(0, flash_handle);
    if(err != ESP_OK) {
        if(flash_handle != WL_INVALID_HANDLE) wl_unmount(flash_handle);
        flash_handle = WL_INVALID_HANDLE;
        ESP_LOGE(TAG, "Flash volume unavailable: %s (contents preserved)", esp_err_to_name(err));
        return FuriStatusError;
    }
    initialized = true;
    ESP_LOGI(TAG, "Onboard storage ready: %u bytes", (unsigned)wl_size(flash_handle));
    return FuriStatusOk;
}

FuriStatus furi_hal_sd_get_card_state(void) {
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_get_card_state();
#endif
    return initialized ? FuriStatusOk : FuriStatusError;
}

uint8_t furi_hal_sd_max_mount_retry_count(void) { return 1; }

FuriStatus furi_hal_sd_info(FuriHalSdInfo* info) {
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_info(info);
#endif
    if(!initialized || !info) return FuriStatusError;
    memset(info, 0, sizeof(*info));
    memcpy(info->product_name, "FLASH", 5);
    info->capacity = wl_size(flash_handle);
    info->sector_size = (uint16_t)wl_sector_size(flash_handle);
    return FuriStatusOk;
}

bool furi_hal_sd_mount(void) {
    if(furi_hal_sd_init(false) != FuriStatusOk) return false;
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_mount();
#endif
    return f_mount(&fatfs_object, DRIVE, 1) == FR_OK;
}

bool furi_hal_sd_unmount(void) {
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_unmount();
#endif
    return f_mount(NULL, DRIVE, 0) == FR_OK;
}
bool furi_hal_sd_release_fatfs(void) {
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_release_fatfs();
#endif
    return furi_hal_sd_unmount();
}
bool furi_hal_sd_is_mounted(void) { return fatfs_object.fs_type != 0; }

uint16_t furi_hal_sd_sector_size(void) {
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_sector_size();
#endif
    return initialized ? (uint16_t)wl_sector_size(flash_handle) : 0;
}
uint32_t furi_hal_sd_sector_count(void) {
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_sector_count();
#endif
    return initialized ? (uint32_t)(wl_size(flash_handle) / wl_sector_size(flash_handle)) : 0;
}
static bool valid_range(uint32_t sector, uint32_t count) {
    uint32_t total = furi_hal_sd_sector_count();
    return count && sector < total && count <= total - sector;
}
bool furi_hal_sd_read_sectors_raw(uint32_t sector, void* buf, uint32_t count) {
    if(!buf || !valid_range(sector, count)) return false;
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_read_sectors_raw(sector, buf, count);
#endif
    size_t size = wl_sector_size(flash_handle);
    return wl_read(flash_handle, (size_t)sector * size, buf, (size_t)count * size) == ESP_OK;
}
bool furi_hal_sd_write_sectors_raw(uint32_t sector, const void* buf, uint32_t count) {
    if(!buf || !valid_range(sector, count)) return false;
#if BOARD_M5STICK_S3
    if(use_card) return sticks3_card_write_sectors_raw(sector, buf, count);
#endif
    size_t size = wl_sector_size(flash_handle);
    size_t offset = (size_t)sector * size, bytes = (size_t)count * size;
    return wl_erase_range(flash_handle, offset, bytes) == ESP_OK &&
           wl_write(flash_handle, offset, buf, bytes) == ESP_OK;
}
