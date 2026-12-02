/* Capture only numeric CPU state in the panic path. No heap, flash writes,
 * logging locks or PSRAM accesses; RTC memory survives the immediate reboot. */
#include "furi_hal_fault_record.h"
#include <esp_attr.h>
#include <esp_rom_sys.h>
#include <esp_private/panic_internal.h>
#include <xtensa_context.h>

#define FAULT_MAGIC 0x4d354643U
static RTC_NOINIT_ATTR volatile FuriHalFaultRecord retained;
static FuriHalFaultRecord previous;

void furi_hal_fault_record_init(void) {
    if(retained.magic == FAULT_MAGIC) {
        previous = retained;
        previous.message[sizeof(previous.message) - 1] = 0;
        esp_rom_printf("[LAST_FAULT] exception=%u pc=0x%08x ra=0x%08x cause=%u addr=0x%08x caller=0x%08x %s\r\n",
            previous.exception, previous.pc, previous.return_address, previous.cause,
            previous.fault_address, previous.furi_caller, previous.message);
    }
    retained.magic = 0;
}
const FuriHalFaultRecord* furi_hal_fault_record_get(void) { return &previous; }

void furi_hal_fault_record_furi(const char* message, uint32_t caller) {
    retained.magic = 0;
    retained.furi_caller = caller;
    unsigned i = 0;
    if(message) for(; i < sizeof(retained.message) - 1 && message[i]; ++i)
        retained.message[i] = message[i];
    retained.message[i] = 0;
    retained.exception = PANIC_EXCEPTION_ABORT;
    retained.pc = caller;
    retained.return_address = retained.sp = retained.cause = retained.fault_address = 0;
    retained.magic = FAULT_MAGIC;
}

void __real_esp_panic_handler(panic_info_t* info);
void IRAM_ATTR __wrap_esp_panic_handler(panic_info_t* info) {
    if(retained.magic != FAULT_MAGIC || info->exception != PANIC_EXCEPTION_ABORT) {
        retained.message[0] = 0;
        retained.furi_caller = 0;
    }
    retained.magic = 0;
    retained.exception = info->exception;
    retained.pc = (uint32_t)info->addr;
    retained.return_address = retained.sp = retained.cause = retained.fault_address = 0;
    /* A cache fault must never read a saved frame from a PSRAM task stack. */
    uintptr_t ptr = (uintptr_t)info->frame;
    if(ptr >= 0x3fc80000U && ptr + sizeof(XtExcFrame) < 0x3fd00000U) {
        const XtExcFrame* frame = info->frame;
        retained.pc = frame->pc;
        retained.return_address = frame->a0;
        retained.sp = frame->a1;
        retained.cause = frame->exccause;
        retained.fault_address = frame->excvaddr;
    }
    retained.magic = FAULT_MAGIC;
    __real_esp_panic_handler(info);
}
