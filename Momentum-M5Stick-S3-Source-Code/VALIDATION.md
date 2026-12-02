# StickS3 validation — 2026-10-28

Target: `m5stack_sticks3`, ESP-IDF 5.4.1, `momentum_m5sticks3`, version `0.1.0-m5s3`.

## Completed

- Full ESP32-S3 firmware build and ESP-IDF partition-size checks.
- Valid ESP image checksum and SHA-256 trailer, verified by esptool 4.11.0.
- 8 MB flash header; current packaged app size 3,595,952 bytes in a 4,194,304-byte slot.
- Two FreeRTOS thread-local slots and the existing PSRAM/stability configuration retained.
- Four-part package offsets verified against ESP-IDF's generated flashing metadata.
- Native C tests compile the actual button state machine and PN532 frame decoder:
  clicks, debounce, double-clicks, holds, chords, three Back actions, startup-held
  buttons, time wraparound, event pairing, frame corruption/truncation, every
  normal response length and 10,000 randomized packets.
- Native C tests compile the actual board driver against simulated I2C/GPIO:
  CS deselection, untouched USB pins, PMIC function masks, battery polling cache,
  stale readings, charging/boost, audio failure with amplifier disabled, RTC BCD,
  invalid dates/weekday, leap day and absent-PMIC behavior.
- Eight packaging tests: correct bundle, wrong project, wrong flash size,
  wrong storage offset, truncated storage image, missing inputs without altering
  output, SD resource preservation and archive traversal rejection.
- Native tests compile the onboard-flash HAL: out-of-range/overflow requests,
  failed I/O, mount/release, and preserving data instead of auto-formatting.
- The generated 3904 KiB filesystem was extracted with ESP-IDF's FAT parser.
  All 291 file contents matched their source bytes and save folders were present.
  Six universal IR databases, ten complete animations with a matching manifest,
  NFC dictionaries, keyboard layouts and file inventories are included.
- The generated binary partition table was decoded and checked: NVS stays at
  0x9000, factory app at 0x10000, files at 0x410000, coredump at 0x7e0000.
- SD archive CRC verified. All original `asset_packs/` file bytes are unchanged.

Binary hashes and exact offsets are recorded in `bin/build-info.json`.

## Physical validation

The first four-part image was flashed and device-verified after a complete 8 MB
backup. The original NVS region was preserved byte-for-byte. The chip identifies
as ESP32-S3-PICO-1 with embedded 8 MB flash and 8 MB PSRAM.

A normal USB reset left the chip in download mode; a watchdog reset successfully
started the OS. The diagnostic boot reached Desktop and qFlipper USB without a
panic, but PMIC initialization failed and the physical LCD stayed black. The user
reported substantial warmth. Hardware testing was stopped, the correct M5Stack
double-click power-off procedure was provided, and the user confirmed power-off
and cooling.

The rebuilt correction retries M5PM1 wake-up transactions (the datasheet documents
that the first transaction after idle sleep fails), tolerates optional PMIC control
registers, gates peripheral startup on successful power setup, moves UART0 console
off PN532 CS, and powers down the audio clocks/amplifier when unused. Native tests
also cover a sleeping PMIC and rejected optional registers. This correction
was flashed and verified on 2026-10-28 after the user confirmed that the disconnected
device cooled. The M5PM1 answered after two wake retries (device ID `50 20 05 4f`),
the display/audio power setup succeeded, and the OS reached Desktop without a
panic in the 25-second boot capture. ES8311 responded; RX8130 did not, so an
external-RTC claim remains unverified for this unit. External SD, CC1101 and PN532
were not detected. A subsequent USB screen stream returned 65 frames, including
six distinct frames, and showed the main Sub-GHz menu. The user confirmed that
the physical LCD/menu work, but reported an artifact at the top edge. The LCD
MY|MV address offset is corrected from 53 to 52 in the next image.

The onboard-storage build was installed and all four images were device-verified
on 2026-10-28. A second complete 8 MiB backup was saved privately first. NVS was
read back before boot and matched the backup byte-for-byte. This build replaces
the second OTA slot with a persistent FAT volume
and uses a 6 KiB internal-RAM stack for the storage worker. Boot no longer probes
an SD adapter, the SD icon is hidden, and Storage settings describe onboard flash.
No automatic formatting occurs if mounting fails. The initial storage.bin write
installs defaults; subsequent firmware updates must omit it to preserve files.
Existing NVS preferences migrate to the file backend when available.

The first boot mounted the internal volume, migrated existing preferences and
selected `L1_Recording_128x51` from the installed animation manifest without an SD
mount failure or a panic in the captured startup. Storage RPC reported 3,928,064
usable bytes with 1,523,712 bytes free after migration. All six universal IR
database sizes were verified on-device. The root/animation manifests, TV database,
MIFARE dictionary and US keyboard layout were read back and matched the source.
A 1280-byte temporary file was written and read, then survived an actual OS reboot;
the animation manifest also persisted and the temporary file was removed. The
reboot can disconnect USB before its RPC acknowledgement, so persistence was
checked in a separate reconnected session. The user confirmed that the random
pixel band at the top is gone and Infrared → Universal Remotes → TVs opens
correctly without an SD/missing-files error. A subsequent 15-second USB screen
stream completed with 57 frames. The user reports that qFlipper and the web
remote work, but also reports a Bluetooth-triggered reboot even when those
clients are disconnected. The later native-log reproduction is documented below.

## Memory / diagnostic correction (stability-v1)

The current package moves decoded animation frames, asset-pack bitmap buffers
and font data into PSRAM. Small frames previously occupied internal driver RAM
because the general allocator prefers internal memory below 1024 bytes. The
onboard-storage boot log showed 66,247 bytes of internal RAM free at the end of
startup; the improvement must be measured after installation. Graphic allocation
failure does not fall back into internal RAM. Native tests compile the actual
allocator and verify small/large allocations, zeroing, and failure behavior.

The package also fixes an infinite loop when registering an already registered
log handler. Fatal Furi errors no longer acquire the ordinary log mutex after
disabling interrupts. A bounded RTC record captures available panic addresses
and a Furi error message across the next reset, exposes them through DeviceInfo
RPC, and prints them on the next boot. The panic hook is linked into IRAM and
does not allocate memory or write flash. Panic-record operation still requires
hardware validation.

The firmware build, image checksum, partition bounds and allocator tests pass.
The matching diagnostic ELF and image are saved privately as stability-v1.
No Bluetooth payloads, transmission timing or broadcast behavior were changed.

The correction was flashed on the identified StickS3 on 2026-10-28. Esptool
verified the application hash after writing 3,594,864 bytes at 0x10000; the
partition table, onboard filesystem and NVS were not rewritten. The full image
SHA-256 is 35a0caf108031c38257ee714f493b571f97b02e208c71d73aca9334292ecca92.
A watchdog reset started the OS. The 25-second boot capture reached Desktop
with the existing Swirl pack and no recorded panic. Startup reported 76,023
bytes of internal RAM free (43,008-byte largest block). This is not a controlled
before/after comparison because the selected animation differs from the earlier
onboard-storage boot.

DeviceInfo RPC returned the new diagnostic fields, with fault_valid=0 and reset
reason 6 (the commanded watchdog reset). The root/animation manifests, TV
database and saved desktop settings remained accessible. Successful startup and
file reads did not establish that the restart was fixed. The user subsequently
reproduced it; the native log identified a brownout as described below.

## Captured Bluetooth brownout / board power budget

The user reproduced the Apple-mode restart after about four transmissions.
With automatic USB-OTG startup temporarily deferred, the native log captured
three successful cycles, then `I BOD: Brownout detector was triggered`. The next
boot reported reset reason 9. This identifies an undervoltage reset; there was
no CPU exception/backtrace in this reproduction. The earlier memory correction
did not resolve this case.

The application explicitly requested +20 dBm, while the controller's ordinary
default was +9 dBm. The new board policy caps controller initialization and
valid runtime `esp_ble_tx_power_set` requests at +3 dBm. Lower requests, unrelated
configuration fields, invalid arguments and SDK errors are preserved. The
caller-owned initialization structure is not modified. The cap is implemented
at the board HAL/link boundary, without changing payloads or sending intervals.
It reduces possible Bluetooth range. Brownout protection and its threshold are
unchanged.

Native tests compile the actual board policy and test all valid power levels
for advertising, default, scanning and a connection; configuration immutability,
lower defaults, null/invalid arguments and SDK error forwarding also pass.
The build and image checksum pass. The link map confirms that the existing
applications' runtime TX-power calls, and controller initialization from serial,
HID, scanner and application code, resolve through the board-policy wrappers.

Stability-v2 was installed on the identified StickS3 and device-verified after
writing only the 3,595,024-byte application at 0x10000. Its SHA-256 is
cdb1104f36047ce37c5a8000f57003c2f95d2b51e9eb1edafb68e0a46a3470e0.
The OS reached Desktop and ordinary BLE profile startup without a brownout in
the boot capture. DeviceInfo RPC reported debug_ble_tx_limit_dbm=3, fault_valid=0
and the expected watchdog-start reset reason 6. File metadata remained available.
The original 9-byte qFlipper startup preference was restored exactly and read
back on the new firmware.

The user repeated the original test after installation and reported that it
works without the previous restart, but nearby devices react less frequently.
The captured initial cycles remain about 104–105 ms apart, and the configured
100 ms interval is unchanged. The observation log contains no brownout message.
A later RPC session confirmed the +3 dBm policy and preserved preference/files,
with fault_valid=0; it reported reset reason 1 rather than the earlier watchdog
reason 6, so this later snapshot does not prove uninterrupted uptime. No CPU
panic was captured. This verifies the reported short reproduction with the
user's confirmation, not the absence of all possible firmware/hardware faults.

## Infrared correction — 2026-10-29

M5Stack's [StickS3 documentation](https://docs.m5stack.com/en/core/StickS3)
requires the shared external 5 V supply for the onboard IR circuitry and a
disabled speaker amplifier during reception. The earlier HAL selected the
correct GPIOs and RMT, but did not acquire this board power supply. TX/RX now
acquires the supply, waits 100 ms for settling and restores the previous request
after stopping. Existing external 5 V input is used without forcing output mode.
Concurrent notification sounds cannot enable the amplifier while receiving.
TX's RMT symbol buffer is explicitly in internal RAM; RX has its pull-up enabled.

Stability-v3 was flashed and reached the learning screen, but an idle receiver
immediately produced `Unknown / 107 samples`. The user confirmed no remote was
pressed. The raw reading was saved to a new diagnostic Remote.ir, read back and
copied privately; after comparison, only this new temporary file was removed.
Its marks were 60–282 us, with a median of 197 us. Automatic learning now rejects
undecoded raw records with no mark at least 300 us. Decoded protocol messages
bypass this qualification, and explicit RAW capture remains unfiltered. Timing
values themselves are not modified or removed.

The native board tests cover supply/speaker ownership, concurrent requests,
external power and failed setup/recovery. The filter test uses every timing in
the physical 107-sample recording and representative NEC/RC5/RC6/SIRC records;
the fixture was independently compared to the original recording. These tests
and the firmware build pass.

Stability-v4 was written at 0x10000 and device-verified (3,595,952 bytes, SHA-256
e12482dfaec5f482d366808a91b17015553311521ad6cfeb1f46270d3427e7f0).
Storage and NVS were not rewritten. Boot reached Desktop without a captured
panic. After opening IR learning, a 12-second USB observation still showed
`Point the remote at IR port and push the button`, without the previous false
success screen. A genuine remote reception and physical TX response still need
confirmation. The BIN ZIP was regenerated and all entries checked against the
current build metadata.

## Rotation, external modules and IR lifecycle — 2026-10-31

Added persistent Screen Rotation to LCD and Notifications. The initial four-way
selector was simplified at the user's request to Normal / Flipped. Previously
stored sideways orientations now load as Normal; Normal and Flipped are retained.
The GUI framebuffer is rotated before scaling; the ST7789 offsets and native
panel orientation are unchanged. Direct-panel games and remote framebuffer
streams are outside this transform. Native tests check every pixel and an
asymmetric full image against independently generated rotations.

The CC1101's SPI path now uses manual CS with a bounded SO/CHIP_RDYn wait before
clocking, including wake from SPWD, plus the reset CS preamble and ready wait
after SRES. Missing/uninitialized devices return failure. Native tests compile
the actual SPI HAL with delayed readiness, absent hardware and failed transfers.
Pin assignments, radio presets and PA tables are unchanged.

NFC now has a saved module selection: PN532 SPI, PN532 I2C and Chameleon Ultra
over BLE. PN532 I2C uses Grove GPIO9/10, separate from PMIC/codec I2C0. It acquires
Grove power for its session; board tests cover overlapping IR/Grove requests and
restore behavior, without forcing output against an existing external supply.
Both PN532 transports validate response length/checksums with the same frame
parser. Opening NFC no longer requires a physically present PN532 just to choose
a BLE backend or inspect saved files. Unsupported PN532-only operations prompt
for that module. Chameleon connection failures no longer start the PN532 scanner
or listener as a fallback. Unit NFC / RFID 2 were deferred by the user.

The IR worker is zero-initialized and clears its stream, counters, decoder and
overrun state before reception. Its timeout is configured before arming RMT.
RX reserves quiet audio with I2S disabled for the session, in addition to the
existing amplifier suppression and supply lease. The timeout timer is restarted
once per RMT burst rather than for every buffered phase. Native tests compile
the actual IR HAL and run repeated RX/TX cycles, checking pulse levels/timings,
carrier configuration, power/audio ownership and cleanup. Carrier/duty, GPIOs,
transmission power and the existing BLE limit were not changed.

These are code corrections and simulated tests. There is no USB StickS3 currently
available for installing this revision. The user's affected CC1101/PN532 belongs
to another person; no physical connection, NFC card operation or real IR TX/RX
success is claimed for this revision. It must be tested on that hardware.

The initial module-correction build completed successfully. That application was 3,599,792 bytes
(14% free in the existing 4 MiB slot), SHA-256
`d2dce2be8ac68066cf0e7b39dd5c2f576e893c28a12630b4886f36ed6e7f75c7`.
Native rotation, actual SPI HAL, IR HAL, board-power scenarios, input/PN532-frame
and idle-IR-filter tests passed. All eight packaging tests passed using a
workspace-local temporary directory. The BIN ZIP was rebuilt and its CRCs,
file set, offsets, sizes and per-file SHA-256 checked against build-info.json.
Bootloader, partitions and storage-image hashes match the prior package.
This revision was not flashed or published.

The Normal / Flipped follow-up also compiled successfully. Its updated BIN ZIP
contains the 3,599,808-byte application, SHA-256
`c8388850ff40b9c1d8086e1e59c9948bb1c6f4e8417653d1ee0863e9318b771e`.
The packaging helper verified all archive entries against the current build
metadata. This follow-up changes the selector and normalizes old sideways
settings at boot; the module, infrared and power settings are unchanged.

Items still to confirm on hardware:

- Backlight including lock/sleep/wake; basic LCD operation and edge correction are confirmed.
- A/B/chord navigation, PIN setup/unlock and Control Center's held-OK action.
- Speaker output, volume and silence after playback; RX8130 time after power off.
- Battery/charging status, deep sleep, power off and external boost behavior.
- USB HID/U2F/CDC/MSC, BLE remote control and Wi-Fi transitions.
- External SD, CC1101, nRF24 and SPI PN532 using the documented wiring.

BMI270 application support, codec microphone capture and a StickS3 Bruce dual-boot
layout are not implemented in this initial port. Prebuilt external apps need
individual hardware testing. No GitHub release or website update was made.

## Chameleon read and CC1101 follow-up — 2026-11-01

The user reports that PN532 works, Chameleon Ultra connects but does not read,
and the remote tester's CC1101 still fails detection. The affected modules are
not available locally. These changes address concrete protocol and HAL defects;
they do not establish which defect caused that tester's failure.

Chameleon connection readiness now requires a successful notification
subscription and GET_APP_VERSION response. A rejected CCCD no longer counts as
a usable reader; pairing-required and command/transport errors are displayed.
Commands are serialized, BLE writes respect the negotiated MTU and advertised
write type, and validated responses pass through a queue rather than shared
mutable response data. The parser handles notification fragmentation,
coalescing, checksum rejection and full 16-bit status codes.

Each read explicitly selects reader mode. Scan decoding validates UID/ATS
lengths and preserves ATQA wire order, including when loading saved card data
into the existing emulation path. RAW read commands activate the field after
scan cleanup and encode the complete 16-bit bit length. This activation flag
does not change RF gain or transmit power. Unsupported NFC-A memory protocols
retain UID/ATQA/SAK identity instead of being incorrectly treated as Classic;
transport errors stop the worker and offer Retry. Both Read and Read Specific
show `Reading NFC card` as soon as a card is detected. This backend implements
13.56 MHz NFC-A, not 125 kHz LF RFID or every NFC protocol.

The reference is RfidResearchGroup/ChameleonUltra revision
`4c5bc2cb6b023d23f7bbc383c9b2b5e39f95419e`, specifically the official firmware
command handlers, frame transport and Python client. Independent on-wire
fixtures test reader mode, fragmented scan replies, corruption/resynchronization,
16-bit status, UID/ATQA/ATS validation, card classification and RAW lengths.
These host tests pass; they do not exercise a physical BLE link or NFC card.

The CC1101 HAL acquires the SDK SPI bus before lowering manual CS. In ESP-IDF
5.4.1, this acquisition configures the selected SPI device before the chip's
SO-ready check and reset preamble. All error paths raise CS before releasing
the SDK bus. The external-device connection check now returns the actual HAL
probe result. Failed detection displays the cached PARTNUM, VERSION and STATUS
bytes plus GPIO wiring, without issuing an extra probe from the UI.
Tests compile the actual SPI HAL and cover delayed readiness, reset timing,
absent hardware, acquire failure and transfer failure; they pass.

CC1101 GPIOs, SPI clock rates, radio presets and PA tables are unchanged.
The existing BLE power cap, IR carrier/duty and board power policy are also
unchanged. There has been no physical flash, module test, GitHub publication
or website deployment for this revision.

The final stability-v6 firmware build passed with 3,602,336 application bytes
and 14% free in the unchanged 4 MiB app slot. Esptool verifies the image
checksum and embedded validation hash. Application SHA-256:
`1ca4cb0f189d9d26595cee4abfe19c182204b089508cfad29287069fe1cc3c5b`.
The regenerated `M5Stick-S3-BIN-files.zip` contains only the four BIN files and
English flashing guide. Its CRCs, entry list, sizes, offsets and every BIN's
SHA-256 match the current build metadata. ZIP SHA-256:
`bcd9bca795d5bb38e4dc3f30bae238a4fb9a5010d8b202f71a5aaac31deac628`.
Bootloader, partition table and storage image match the preceding package.
For an existing installation, write only the app at 0x10000 to retain files
and NVS. The matching ELF/BIN diagnostic pair is retained privately.
