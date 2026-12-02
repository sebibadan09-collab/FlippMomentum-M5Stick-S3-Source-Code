#pragma once
#include "sticks3_fake_hal.h"
typedef struct { int unused; } esp_partition_t;
#define ESP_PARTITION_TYPE_DATA 1
#define ESP_PARTITION_SUBTYPE_DATA_FAT 0x81
const esp_partition_t* esp_partition_find_first(int type, int subtype, const char* label);
const char* esp_err_to_name(esp_err_t error);
