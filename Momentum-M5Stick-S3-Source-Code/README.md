# Momentum Port — M5Stick S3

A separate Momentum ESP32 port for **M5Stack StickS3**, with 8 MB flash and 8 MB OPI PSRAM.

The 2026-11-16 source handover contains a USB Storage ownership correction reviewed
without compilation or runtime tests. See [HANDOVER.md](HANDOVER.md) for build
instructions, the change details and remaining security work.

**Status:** installed and tested on the user's StickS3. The LCD edge artifact is gone,
onboard files work without an SD card, and Universal Remotes → TVs opens correctly.
File writes were verified across a reboot. Audio, USB modes and external modules
still need individual hardware validation. See [VALIDATION.md](VALIDATION.md).

## Hardware and system

- ST7789P3 LCD, 240×135 landscape, with aspect-fit scaling of the 128×64 interface.
- Front A and side B buttons, with double presses, holds and directional chords.
- M5PM1 power management, battery voltage, charging status, boost and shutdown.
- ES8311 speaker, onboard IR TX/RX, optional RX8130 clock detection, Wi-Fi, BLE and native USB.
- The existing port's desktop, animations, Control Center, PIN lockscreen, file browser, Momentum settings, Bad KB USB/BLE, U2F and remote-control/RPC code.
- Menu styles: List, Wii, DSi, PS4, Vertical, C64, Compact, MNTM and CoverFlow.

See [PINOUT.md](PINOUT.md): expansion GPIOs match **Bruce 1.16.1's StickS3 profile**.
LCD and external SPI use separate controllers. CC1101, PN532 and nRF24 require external modules. A compatible external SPI microSD adapter can provide the /ext volume when a readable card is present at boot. Otherwise /ext uses onboard flash. See [PINOUT.md](PINOUT.md) for wiring and how to transfer files before switching volumes.

**Infrared → GPIO Settings** selects the built-in or external transmitter
and receiver independently. External TX uses GPIO1 and external RX uses GPIO44.

**Settings → LCD and Notifications → Screen Rotation** selects **Normal** or
**Flipped** (upside down) and remembers the selection across reboots. The 128×64 system UI is
rotated and scaled without changing the LCD's calibrated offsets. Direct-panel
game renderers retain their own display handling; USB screen streaming retains
the normal 128×64 framebuffer.

**NFC → Module** selects **PN532 (SPI)**, **PN532 (I2C)** or
**Chameleon Ultra (BLE)**. The selection is saved. The NFC menu and saved files
can be opened without a PN532; a connection prompt appears when a hardware
operation needs it. Chameleon connection failures stay on the chosen backend
and allow retry, without silently starting a disconnected PN532. The M5Stack
Unit NFC / RFID 2 backends are not included in this build.

Chameleon Ultra is marked connected only after successful notification setup
and a firmware-protocol handshake. Its NFC-A reader handles NTAG/Ultralight and
MIFARE Classic reads; other ISO14443-A cards retain their UID/ATQA/SAK identity
instead of being misidentified as Classic. A transport or reader-mode failure
shows an error and Retry. The read screen identifies itself as **13.56 MHz
NFC-A**; this backend does not implement 125 kHz RFID reading.

Core settings and Momentum preferences have an NVS fallback without SD. Battery percentage is estimated from voltage. RGB ring controls are hidden because there is no ring. The BMI270 IMU and codec microphone are not exposed to apps in this initial port. The T-Embed 16 MB Bruce dual-boot layout is disabled. Not every Flipper app or protocol is implemented or hardware-tested.

Speaker output is scaled to 70% of full amplitude for the small battery. The amplifier
and I2S clocks are disabled after use and when codec initialization fails.

BLE controller defaults and runtime power requests are capped at **+3 dBm** on
StickS3. A captured radio test at the application's previous +20 dBm setting
triggered the brownout detector. This limit reduces peak current and may reduce
Bluetooth range. The brownout detector remains enabled at its existing threshold.

Infrared TX/RX acquires the shared 5 V supply for the duration of the operation
and restores the previous request afterwards. An already powered external input
is used without forcing that rail into output mode. IR reception suppresses
the speaker amplifier and reserves quiet audio with I2S stopped, including
concurrent notification sounds. The receiver
uses RMT on GPIO42; transmission uses GPIO46. Automatic learning rejects the
measured short-mark ambient noise when it cannot decode a protocol. Explicit
RAW learning preserves the original unfiltered timings.

CC1101 SPI waits for SO/CHIP_RDYn after CS assertion and reset. A missing or
unresponsive module times out instead of holding the UI indefinitely. Radio
presets, PA tables, BLE power limits and IR carrier/duty settings are unchanged.
These corrections have passed native tests and compilation; the latest module
and real-remote operation still require a test on the affected hardware.

U2F is an experimental software authenticator with its identity in internal NVS. Keep another recovery method for accounts used with it.

## Buttons

| Action | Key |
| --- | --- |
| A short press | OK |
| Hold A | OK held / long press, including Control Center's 2.5-second action |
| B short press | Down / next |
| B double press | Up / previous |
| Hold B for 0.6 seconds | Back |
| Hold A, short press B | Right |
| Hold A, double press B | Left |

A B single press waits 250 ms to distinguish a double press. Chords consume the A click. Startup-held keys do not generate phantom clicks. To unlock keypad lock, perform Back three times. PIN/text entry has all four directions.

The separate side power/reset button follows M5Stack's hardware behavior:
single click powers on/resets, double click powers off, and a long press enters download mode.

## Build

Use an **ESP-IDF 5.4.1 terminal** with its Python environment active:

```text
python tools/build_m5stick_s3.py
```

This builds only StickS3 and prepares files in `bin`. It does not flash or publish. Generated configuration stays inside `build_m5stick_s3`.

Manual equivalent:

```text
idf.py --no-ccache -B build_m5stick_s3 -D FLIPPER_BOARD=m5stack_sticks3 -D IDF_TARGET=esp32s3 -D SDKCONFIG=build_m5stick_s3/sdkconfig reconfigure
ninja -C build_m5stick_s3 -j4
```

`partitions_internal_8mb.csv` defines one 4 MiB application and a 3904 KiB onboard
filesystem with wear levelling. There is no second OTA slot or Bruce dual boot.
The image project name is `momentum_m5sticks3`. Updates use USB at `0x10000`;
write the application alone to retain files. The public T-Embed web flasher does
not support StickS3 yet.

## Files

[bin/FLASHING.md](bin/FLASHING.md) lists the four firmware files and offsets.
No SD card is required. First install includes `storage.bin` at `0x410000`, with:

- Universal IR databases for TVs, audio, ACs, fans, LEDs and projectors.
- Ten selected dolphin animations, their matching manifest and first-boot data.
- NFC dictionaries/reference files and Bad KB keyboard layouts.
- `Manifest`, SHA-256 file inventory and empty folders for saved files/apps.

Files are accessible through the regular browser and qFlipper/RPC. Space is
limited; check Settings → Storage before uploading large apps or asset packs.
The complete `sdcard.zip` is an optional source of additional files, not an image
to unpack in full into the onboard volume. Asset pack files are unchanged.
External apps remain experimental; T-Embed native-resolution games and known
board-specific tools are omitted. Reflashing `storage.bin` replaces saved files;
ordinary updates must write only `momentum_m5sticks3.bin`.

## Credits

- [Sor3nt / Flipper-Zero-ESP32-Port](https://github.com/Sor3nt/Flipper-Zero-ESP32-Port): original ESP32 port.
- [Next-Flip / Momentum-Firmware](https://github.com/Next-Flip/Momentum-Firmware): UI, assets and system code.
- [Bruce 1.16.1](https://github.com/pr3y/Bruce/tree/1.16.1/boards/m5stack-sticks3): expansion pin assignments.
- [M5Stack StickS3](https://docs.m5stack.com/en/core/StickS3) and [M5Unified 0.2.27](https://github.com/m5stack/M5Unified/tree/0.2.27): hardware/register references.

Copyright and license notices remain in the sources and `licenses`.
