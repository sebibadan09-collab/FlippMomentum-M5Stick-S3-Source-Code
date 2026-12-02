# M5Stick S3 pinout

These are ESP32 GPIO numbers. External assignments match Bruce 1.16.1's
`m5stack-sticks3.ini` and `interface.cpp`; onboard wiring follows M5Stack's schematic.

| External signal | GPIO |
| --- | --- |
| Shared SPI SCK / MISO / MOSI | 5 / 4 / 6 |
| SD CS | 7 |
| CC1101 CS / GDO0 | 2 / 3 |
| nRF24 CSN / CE | 8 / 1 |
| PN532 SPI CS | 43 |
| PN532 I2C SDA / SCL (Hat2 G0 / G1) | 0 / 1 |
| Bruce UART TX / RX reference | 43 / 44 |
| Bruce GPS TX / RX reference | 9 / 10 |

SPI modules share the bus with separate CS lines. Select PN532 (SPI), set the
module's switches to SPI, connect common GND
and use 3.3 V logic. CC1101 GDO2 and nRF24 IRQ are unassigned. PN532 CS and UART TX
both use GPIO43 and cannot be used together. UART/GPS rows document wiring; they
do not add missing UART/GPS application support.

For PN532 (I2C), select that backend and set the module's switches to I2C:
SDA = GPIO0 (Hat2 G0), SCL = GPIO1 (Hat2 G1), address = 0x24 (7-bit). SPI CS43 is not used in this
mode. The firmware enables the Grove power supply while using this backend and
restores it on exit. Grove's red wire supplies 5 V; use it only with a module
whose power input accepts 5 V, otherwise use the module's specified supply.
All ESP32 signal lines remain 3.3 V logic. Never connect a bare CC1101 to 5 V.

Chameleon Ultra uses BLE and does not require these GPIO connections. Choose
NFC → Module → Chameleon Ultra, then Read; a PN532 is not required for this path.
PN532 SPI and CC1101 can share 5/4/6 because they use different CS pins (43/2).

### PN532 (I2C) and RDM6300 on the Hat2 header

Current configuration (physical Hat2 pins from M5Stack's StickS3 pin map):

| Module | Signal | StickS3 GPIO / supply | Physical Hat2 pin |
| --- | --- | --- | --- |
| PN532 (I2C) | GND | GND | 1 |
| PN532 (I2C) | VCC | EXT_5V | 3 |
| PN532 (I2C) | SDA | G0 (GPIO0) | 5 |
| PN532 (I2C) | SCL | G1 (GPIO1) | 7 |
| RDM6300 | GND | GND | 1 |
| RDM6300 | VCC (5 V) | EXT_5V | 3 |
| RDM6300 | TX -> ESP32 RX | G44 (GPIO44) | 12 |

NFC -> Module defaults to PN532 (I2C), address 0x24; set the module's switches to
I2C. The firmware enables EXT_5V while the NFC or 125 kHz app is active. GPIO0 is the
ROM boot pin, so SDA must not be held low during reset; the module's pull-up to
3.3 V is fine. Do not connect a PN532 board whose I2C pull-ups go to 5 V. GPIO1 is
shared with nRF24 CE and external IR TX: disconnect them while the PN532 is on G1.

The 125 kHz app reads EM4100 tags through the RDM6300 (UART1, 9600 8N1, RX only).
The RDM6300 is read-only: emulation and writing are unavailable. Use a module whose
TX output is 3.3 V. The Grove port (GPIO9/GPIO10) is no longer used by the PN532.

### CC1101, PN532 SPI and microSD wiring

GPIO numbers are not the physical Hat2 connector pin numbers. M5Stack's
[StickS3 pin map](https://docs.m5stack.com/en/core/StickS3#hat2-bus) lists:

| Module signal | StickS3 GPIO / supply | Physical Hat2 pin |
| --- | --- | --- |
| VCC | 3V3_L2 | 13 |
| GND | GND | 1 |
| SCK | GPIO5 | 2 |
| SO / MISO | GPIO4 | 4 |
| SI / MOSI | GPIO6 | 6 |
| CC1101 CSN | GPIO2 | 14 |
| CC1101 GDO0 | GPIO3 | 16 |
| PN532 SPI SS / CS | GPIO43 | 10 |
| microSD CS | GPIO7 | 8 |

The VCC row applies to modules that accept a 3.3 V supply. Use a microSD
adapter designed for 3.3 V power and logic with the required card pull-ups.
Module DO connects to MISO and DI connects to MOSI. Use separate chip-select
lines when sharing SPI, and keep the inactive modules' MISO outputs high
impedance. Some adapters with onboard level shifters fail this requirement.

Use a FAT32 card and connect the adapter before turning the StickS3 on.
A readable card becomes the /ext volume. Without a readable card, /ext uses
onboard flash. Copy any wanted files and resources from onboard /ext to the
card before switching. Power off before connecting or removing the card.

Use the connector's documented orientation. The CC1101 connection error shows
the last probe's part number (P), version (V) and status (S) in hexadecimal.

### External infrared

| Signal | StickS3 GPIO / supply | Physical Hat2 pin |
| --- | --- | --- |
| IR TX module IN | GPIO1 | 7 |
| IR RX module OUT | GPIO44 | 12 |
| GND | GND | 1 |
| VCC for compatible 3.3 V modules | 3V3_L2 | 13 |

In **Infrared → GPIO Settings**, choose **Signal Output → GPIO1** for an
active-high transmitter module or transistor driver, and **Signal Input →
GPIO44** for an active-low demodulating receiver. Each setting also offers
**Built-in**. Use a receiver with a 3.3 V logic output. Drive a bare emitter
through a current-limited transistor circuit. External IR TX and nRF24 CE
share GPIO1, so disconnect the nRF24 before using external TX.

| Onboard signal / device | GPIO / address |
| --- | --- |
| LCD MOSI / SCK | 39 / 40 |
| LCD DC / CS / reset / backlight | 45 / 41 / 21 / 38 |
| Front A / side B | 11 / 12, active low |
| Internal I2C SDA / SCL | 47 / 48 |
| M5PM1 | I2C 0x6E |
| PMIC GPIO0 | Charge status, active low |
| PMIC GPIO2 / GPIO3 | LCD/audio L3B enable / speaker amplifier |
| ES8311 | I2C 0x18 |
| I2S MCLK / BCLK / LRCK | 18 / 17 / 15 |
| Speaker data / microphone data | 14 / 16 |
| RX8130 RTC | I2C 0x32 |
| BMI270 IMU | I2C 0x68, application support pending |
| IR TX / RX | 46 / 42 |
| Native USB D− / D+ | 19 / 20 |

The power button belongs to M5PM1. ESP32 GPIO0 is the ROM boot pin.
Power/reset button: single click powers on/resets, double click powers off,
long press enters download mode (official StickS3 hardware behavior).
Old M5StickC `pins_arduino.h` files are not a StickS3 pinout.
