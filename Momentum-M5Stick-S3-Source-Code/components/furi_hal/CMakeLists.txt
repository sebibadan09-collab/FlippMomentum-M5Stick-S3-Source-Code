# Board selection: pass -DFLIPPER_BOARD=<board_name> to idf.py build
# Available boards (see boards/ directory and targets/ directory):
#   waveshare_c6_1.9        - Waveshare ESP32-C6-LCD-1.9 (default, touch input)
#   waveshare_c6_1.47       - Waveshare ESP32-C6-LCD-1.47 (touch input + IMU)
#   lilygo_t_embed_cc1101   - LilyGo T-Embed CC1101 (ESP32-S3, encoder input, CC1101/NFC/IR)
if(NOT DEFINED FLIPPER_BOARD)
    set(FLIPPER_BOARD "m5stack_sticks3" CACHE STRING "Target board for Flipper ESP32 port")
endif()
message(STATUS "Flipper board: ${FLIPPER_BOARD}")

set(FURI_HAL_SRCS
    "m5stick_s3_board.c"
    "furi_hal.c"
    "furi_hal_cortex.c"
    "furi_hal_memory.c"
    "furi_hal_rtc.c"
    "furi_hal_rtc_alarm.c"
    "furi_hal_power.c"
    "furi_hal_debug.c"
    "furi_hal_interrupt.c"
    "furi_hal_bt.c"
    "furi_hal_ble_power.c"
    "furi_hal_crypto.c"
    "furi_hal_flash.c"
    "furi_hal_info.c"
    "furi_hal_fault_record.c"
    "furi_hal_region.c"
    "furi_hal_version.c"
    "furi_hal_gpio.c"
    "furi_hal_resources.c"
    "furi_hal_usb.c"
    "furi_hal_usb_cdc.c"
    "furi_hal_light.c"
    "furi_hal_vibro.c"
    "furi_hal_speaker.c"
    "furi_hal_spi_bus.c"
    "furi_hal_spi.c"
    "furi_hal_subghz.c"
    "furi_hal_nfc.c"
    "furi_hal_random.c"
    "furi_hal_storage_flash.c"
    "furi_hal_touch.c"
    "furi_hal_infrared.c"
    "furi_hal_rfid.c"
    "furi_hal_bq27220.c"
    "furi_hal_bq25896.c"
    "fatfs_compat.c"
)

#OLED MOD
if(FLIPPER_BOARD STREQUAL "m5stack_sticks3")
    list(APPEND FURI_HAL_SRCS "furi_hal_sd.c")
    # The storage facade selects the SPI card or onboard flash at boot.
    foreach(operation presence_init is_present init get_card_state info max_mount_retry_count mount unmount is_mounted release_fatfs read_sectors_raw write_sectors_raw sector_count sector_size)
        set_property(SOURCE furi_hal_sd.c APPEND PROPERTY COMPILE_DEFINITIONS
            "furi_hal_sd_${operation}=sticks3_card_${operation}")
    endforeach()
endif()

if(FLIPPER_BOARD STREQUAL "thormini")
    list(APPEND FURI_HAL_SRCS "furi_hal_display_sh1106.c")
else()
     list(APPEND FURI_HAL_SRCS "furi_hal_display.c")
endif()


set(FURI_HAL_REQUIRES
    furi toolbox input driver esp_lcd fatfs sdmmc datetime
    ble_hid ble_serial ble_profile furi_ble flipper_protobuf
    esp_adc esp_driver_rmt esp_driver_i2s nvs_flash
    app_update esp_partition esp_app_format wear_levelling
)

# HID backend: TinyUSB on SoCs with USB-OTG, stub elsewhere.
if(IDF_TARGET STREQUAL "esp32s3" OR IDF_TARGET STREQUAL "esp32s2")
    list(APPEND FURI_HAL_SRCS
        "furi_hal_usb_hid_tinyusb.c"
        "furi_hal_usb_hid_u2f.c"
        "furi_hal_u2f_random.c"
        "furi_hal_usb_tinyusb_composite.c"
        "furi_hal_usb_msc.c"
    )
    list(APPEND FURI_HAL_REQUIRES espressif__esp_tinyusb mbedtls bootloader_support)
else()
    list(APPEND FURI_HAL_SRCS "furi_hal_usb_hid_stub.c")
endif()

idf_component_register(
    SRCS ${FURI_HAL_SRCS}
    INCLUDE_DIRS "." ".." "../.." "boards"
    REQUIRES ${FURI_HAL_REQUIRES}
)

# Set board include path as compile definition
target_compile_definitions(${COMPONENT_LIB} PUBLIC
    BOARD_INCLUDE="board_${FLIPPER_BOARD}.h"
)
if(MOMENTUM_BOOT_DIAGNOSTICS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE MOMENTUM_BOOT_DIAGNOSTICS=1)
endif()
target_link_options(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=esp_panic_handler"
    "-Wl,--wrap=esp_bt_controller_init"
    "-Wl,--wrap=esp_ble_tx_power_set"
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-error=implicit-function-declaration
    -Wno-error=builtin-declaration-mismatch
)
