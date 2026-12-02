/* Compile the actual flash storage HAL, including its range checks. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include "furi_hal_sd.h"
#include "wear_levelling.h"
#include "fatfs.h"

FATFS fatfs_object;
static esp_partition_t partition;
static bool present = true, fail_mount, fail_erase, fail_read;
static unsigned erases, writes, reads, mounts, closes;
static size_t last_offset, last_size;
const esp_partition_t* esp_partition_find_first(int type, int subtype, const char* label) {
    assert(type == 1 && subtype == 0x81 && !strcmp(label, "storage"));
    return present ? &partition : NULL;
}
const char* esp_err_to_name(esp_err_t err) { (void)err; return "test"; }
esp_err_t wl_mount(const esp_partition_t* p, wl_handle_t* h) {
    assert(p == &partition); ++mounts;
    if(fail_mount) return ESP_FAIL;
    *h = 2; return ESP_OK;
}
esp_err_t wl_unmount(wl_handle_t h) { assert(h == 2); ++closes; return ESP_OK; }
size_t wl_size(wl_handle_t h) { assert(h == 2); return 4096 * 10; }
size_t wl_sector_size(wl_handle_t h) { assert(h == 2); return 4096; }
esp_err_t ff_diskio_register_wl_partition(unsigned char drive, wl_handle_t h) {
    assert(drive == 0 && h == 2); return ESP_OK;
}
esp_err_t wl_read(wl_handle_t h, size_t off, void* buf, size_t size) {
    assert(h == 2 && buf); ++reads; last_offset = off; last_size = size;
    return fail_read ? ESP_FAIL : ESP_OK;
}
esp_err_t wl_erase_range(wl_handle_t h, size_t off, size_t size) {
    assert(h == 2); ++erases; last_offset = off; last_size = size;
    return fail_erase ? ESP_FAIL : ESP_OK;
}
esp_err_t wl_write(wl_handle_t h, size_t off, const void* buf, size_t size) {
    assert(h == 2 && buf); ++writes; last_offset = off; last_size = size; return ESP_OK;
}
FRESULT f_mount(FATFS* fs, const TCHAR* path, int now) {
    assert(!strcmp(path, "0:")); (void)now;
    fatfs_object.fs_type = fs ? 12 : 0; return FR_OK;
}
static const char* card_mode;
static unsigned card_probes, card_unmounts, card_reads, card_writes;
FuriStatus sticks3_card_init(bool reset) { (void)reset; return FuriStatusOk; }
FuriStatus sticks3_card_get_card_state(void) { return FuriStatusOk; }
FuriStatus sticks3_card_info(FuriHalSdInfo* info) {
    info->capacity = 512 * 100;
    return FuriStatusOk;
}
bool sticks3_card_mount(void) {
    ++card_probes;
    fatfs_object.fs_type = strcmp(card_mode, "card") == 0 ? 12 : 0;
    return strcmp(card_mode, "absent") != 0;
}
bool sticks3_card_unmount(void) {
    ++card_unmounts;
    fatfs_object.fs_type = 0;
    return true;
}
bool sticks3_card_release_fatfs(void) {
    fatfs_object.fs_type = 0;
    return true;
}
uint16_t sticks3_card_sector_size(void) { return 512; }
uint32_t sticks3_card_sector_count(void) { return 100; }
bool sticks3_card_read_sectors_raw(uint32_t sector, void* buf, uint32_t count) {
    assert(sector == 99 && buf && count == 1);
    ++card_reads;
    return true;
}
bool sticks3_card_write_sectors_raw(uint32_t sector, const void* buf, uint32_t count) {
    assert(sector == 99 && buf && count == 1);
    ++card_writes;
    return true;
}
int main(int argc, char** argv) {
    char buf[4096]; FuriHalSdInfo info;
    card_mode = argc > 1 ? argv[1] : "absent";
    if(strcmp(card_mode, "card") == 0) {
        assert(furi_hal_sd_mount() && furi_hal_sd_is_mounted());
        assert(furi_hal_sd_info(&info) == FuriStatusOk && info.capacity == 51200);
        assert(furi_hal_sd_sector_size() == 512);
        assert(furi_hal_sd_release_fatfs() && !furi_hal_sd_is_mounted());
        assert(!furi_hal_sd_read_sectors_raw(99, buf, 2));
        assert(furi_hal_sd_read_sectors_raw(99, buf, 1));
        assert(furi_hal_sd_write_sectors_raw(99, buf, 1));
        assert(card_reads == 1 && card_writes == 1 && mounts == 0 && card_unmounts == 0);
        puts("PASS: external SD stays selected during USB raw access");
        return 0;
    }
    assert(!furi_hal_sd_read_sectors_raw(0, buf, 1));
    present = false;
    assert(!furi_hal_sd_is_present());
    assert(furi_hal_sd_init(false) == FuriStatusError);
    assert(mounts == 0 && erases == 0);
    present = true; fail_mount = true;
    assert(furi_hal_sd_init(false) == FuriStatusError);
    assert(erases == 0 && writes == 0); /* Never auto-format on failure. */
    fail_mount = false;
    assert(furi_hal_sd_mount());
    assert(furi_hal_sd_is_mounted());
    assert(furi_hal_sd_info(&info) == FuriStatusOk && info.capacity == 40960);
    assert(furi_hal_sd_sector_count() == 10 && furi_hal_sd_sector_size() == 4096);
    assert(furi_hal_sd_read_sectors_raw(9, buf, 1));
    assert(last_offset == 9 * 4096 && last_size == 4096);
    unsigned before = reads;
    assert(!furi_hal_sd_read_sectors_raw(10, buf, 1));
    assert(!furi_hal_sd_read_sectors_raw(9, buf, 2));
    assert(!furi_hal_sd_read_sectors_raw(UINT_MAX, buf, UINT_MAX));
    assert(!furi_hal_sd_read_sectors_raw(0, NULL, 1));
    assert(!furi_hal_sd_read_sectors_raw(0, buf, 0));
    assert(reads == before);
    fail_read = true;
    assert(!furi_hal_sd_read_sectors_raw(0, buf, 1));
    assert(!furi_hal_sd_write_sectors_raw(UINT_MAX, buf, UINT_MAX));
    assert(erases == 0 && writes == 0);
    fail_erase = true;
    assert(!furi_hal_sd_write_sectors_raw(1, buf, 1));
    assert(writes == 0);
    fail_erase = false;
    assert(furi_hal_sd_write_sectors_raw(1, buf, 1));
    assert(writes == 1 && last_offset == 4096 && last_size == 4096);
    assert(furi_hal_sd_release_fatfs() && !furi_hal_sd_is_mounted());
    assert(furi_hal_sd_get_card_state() == FuriStatusOk); /* MSC raw access remains valid. */
    assert(furi_hal_sd_mount() && furi_hal_sd_is_mounted());
    assert(card_probes == 1 && card_unmounts == 1 && card_reads == 0);
    puts("PASS: onboard flash bounds, no auto-format, I/O failures and mount/release");
    return 0;
}
