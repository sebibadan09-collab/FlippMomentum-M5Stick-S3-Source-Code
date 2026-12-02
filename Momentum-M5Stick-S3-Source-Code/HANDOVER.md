# M5Stick S3 source handover

Prepared on 2026-11-16 for continued development. This snapshot includes the
M5Stick S3 port, app sources, managed component sources, licenses, build tools
and the sdcard.zip resource input used to generate onboard storage.

The latest changes received source review and secret scanning only, as requested
by the owner. They have not been compiled, flashed or runtime-tested in this
handover. Earlier build/device observations are recorded in VALIDATION.md.

## Build

Use ESP-IDF 5.4.1 with its ESP32-S3 toolchain, Python environment, CMake and Ninja.
Open an ESP-IDF terminal in this folder, then run

```text
python tools/build_m5stick_s3.py --build-dir build_m5stick_s3
```

The board is m5stack_sticks3 with 8 MB flash and 8 MB OPI PSRAM. The build tool
generates bin/FLASHING.md and bin/build-info.json alongside the four flash images.
For an existing installation with this partition layout, app-only updates write
momentum_m5sticks3.bin at 0x10000. Writing storage.bin replaces onboard files.

Keep sdcard.zip in the root. tools/prepare_m5stick_internal.py selects essential
resources from it and generates the onboard FAT image. PINOUT.md documents SPI
microSD, PN532, CC1101 and external infrared wiring. At boot a readable SPI card
becomes /ext, otherwise /ext uses the onboard FAT partition.

## Latest USB Storage correction

The active file service is applications/services/storage, selected by
fam_config.py. components/storage/storage.c is an older, unused implementation.
The file service refuses an unmount while file handles remain open. The desktop
scene releases its animation and file resources before requesting that unmount.

The new MSC I/O mutex serializes sector transfers with stop. Disconnect waits
for an ongoing transfer before allowing FatFs to mount again. The USB composite
is torn down before the local volume is restored. Read/write callbacks validate
the LUN, whole-sector alignment, transfer size and media bounds. SYNCHRONIZE
CACHE (10) acknowledges the HAL's synchronous writes. The configured 4096-byte
MSC buffer covers 512-byte microSD and 4096-byte onboard flash sectors.

The host must eject its drive before Disconnect so its own cached writes reach
the device. End-to-end USB Storage operation still needs confirmation on the
target and host OS, including repeated entry/exit and both storage backends.

## Security review

Gitleaks 8.30.1 scanned approximately 130 MB of the source on 2026-11-16. Its 32
findings were inspected and identified as PEM delimiter strings, identifiers,
public AES vectors and NFC/protocol constants. No personal account credential
or device identity was identified by this review. The sdcard.zip entry names
were checked for unsafe paths and identity/credential filenames. Its u2f folder
contains only README.txt.

The source handover excludes local diagnostics, Git history, build caches,
compiled app/firmware outputs and personal environment/keystore files. Existing
test sources are retained for the next maintainer. No tests were run for this
handover, and the review is limited to secrets, storage ownership, sector I/O
and the existing WebFS access checks.

Remaining security work includes the ESP-IDF/dependency advisory assessment,
HTTP Basic credentials travelling over HTTP, software U2F/NVS key protection
and trusted-code execution for third-party apps. The CMake configure step also
invokes tools/patch_wifi_lib.py against the installed SDK archive, which affects
other builds sharing that SDK. Review that build side effect before using a
shared SDK installation. Source details are in SECURITY.md and the historical
SECURITY-REVIEW.md.

Espressif maintains its current advisory list at
[ESP-IDF vulnerabilities](https://github.com/espressif/esp-idf/blob/master/docs/en/security/vulnerabilities.rst).
The existing DHCP parser finding is described in
[GHSA-g764-gwc3-75m5](https://github.com/espressif/esp-idf/security/advisories/GHSA-g764-gwc3-75m5).
This handover does not establish which later advisory fixes are present in the
locally installed 5.4.1 SDK. Preserve the original authors' source notices and
the licenses included throughout this tree when redistributing changes.
