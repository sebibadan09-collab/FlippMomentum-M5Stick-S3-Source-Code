#pragma once
#include <stdint.h>
typedef struct {
    uint32_t magic, exception, pc, return_address, sp, cause, fault_address, furi_caller;
    char message[64];
} FuriHalFaultRecord;
void furi_hal_fault_record_init(void);
const FuriHalFaultRecord* furi_hal_fault_record_get(void);
void furi_hal_fault_record_furi(const char* message, uint32_t caller);
