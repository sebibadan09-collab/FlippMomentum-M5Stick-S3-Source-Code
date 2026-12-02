#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <datetime/datetime.h>

bool sticks3_board_init(void);
void sticks3_board_early_init(void);
bool sticks3_power_present(void);
uint16_t sticks3_battery_mv(void);
uint16_t sticks3_usb_mv(void);
bool sticks3_is_charging(void);
bool sticks3_boost(bool enable);
bool sticks3_charge(bool enable);
bool sticks3_power_off(void);
bool sticks3_speaker(bool enable);
/* Keep the IR supply available and suppress PA interference during reception. */
bool sticks3_ir_acquire(bool receiving);
bool sticks3_ir_release(void);
/* Grove power ownership, sharing the supply with the onboard IR circuit. */
bool sticks3_external_power_acquire(void);
bool sticks3_external_power_release(void);
bool sticks3_rtc_read(DateTime* datetime);
bool sticks3_rtc_write(const DateTime* datetime);
