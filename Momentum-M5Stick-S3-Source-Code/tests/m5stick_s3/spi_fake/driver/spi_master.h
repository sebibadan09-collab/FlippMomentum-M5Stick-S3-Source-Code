#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int esp_err_t;
enum {ESP_OK, ESP_FAIL, ESP_ERR_INVALID_STATE, ESP_ERR_TIMEOUT,
      SPI2_HOST, SPI3_HOST, SPI_DMA_CH_AUTO};
typedef void* spi_device_handle_t;
typedef struct {int mosi_io_num, miso_io_num, sclk_io_num, quadwp_io_num,
                    quadhd_io_num, max_transfer_sz;} spi_bus_config_t;
typedef struct {int clock_speed_hz, mode, spics_io_num, queue_size, flags;} spi_device_interface_config_t;
typedef struct {size_t length; const void* tx_buffer; void* rx_buffer;} spi_transaction_t;
int spi_bus_initialize(int host, const spi_bus_config_t* config, int dma);
int spi_bus_add_device(int host, const spi_device_interface_config_t* config, spi_device_handle_t* device);
int spi_bus_remove_device(spi_device_handle_t device);
int spi_device_polling_transmit(spi_device_handle_t device, spi_transaction_t* transaction);
int spi_device_acquire_bus(spi_device_handle_t device, uint32_t wait);
void spi_device_release_bus(spi_device_handle_t device);
const char* esp_err_to_name(int error);
