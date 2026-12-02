# StickS3 host tests

The C tests link the actual production sources. They simulate input or I2C/GPIO;
they do not operate a physical radio or device.

Run from the firmware root with a C17 compiler (replace `cc` with the local compiler):

```sh
cc -std=c17 -Icomponents/input -Icomponents/furi_hal -Itargets/m5stack_sticks3 tests/m5stick_s3/test_input_and_frames.c targets/m5stack_sticks3/sticks3_input.c -o test_input
./test_input
cc -std=c17 -Itests/m5stick_s3/fake -Icomponents -Icomponents/furi_hal tests/m5stick_s3/test_board.c components/furi_hal/m5stick_s3_board.c -o test_board
./test_board
./test_board --missing
./test_board --legacy-pmic
./test_board --sleeping-pmic
cc -std=c17 -Itests/m5stick_s3/fake -Icomponents -Icomponents/furi_hal tests/m5stick_s3/test_flash_storage.c components/furi_hal/furi_hal_storage_flash.c -o test_flash
./test_flash
python -m unittest discover -s tests/m5stick_s3 -p 'test_*.py' -v
```

MSVC `/std:c17` also works; the tests were run with Visual Studio 2022 Build Tools.

The board test also covers IR power ownership, speaker suppression throughout
RX, concurrent power/audio requests, external 5 V input and failed power setup.
The IR filter regression uses the exact 107 timings captured from a spurious
reading on the physical StickS3, plus representative NEC/RC5/RC6/SIRC timing
records. It does not replace physical reception or transmission testing:

```sh
cc -std=c17 -Icomponents/furi_hal -Ilib/infrared/worker tests/m5stick_s3/test_ir_rx_filter.c -o test_ir_filter
./test_ir_filter
```

The rotation test checks every source pixel in all four directions and compares
an asymmetric image with an independent forward rotation. The CC1101 test
compiles the actual SPI HAL against simulated GPIO/SPI and checks oscillator
wake-up, reset completion, missing-module timeout, and transaction failures.
The IR HAL test runs eight RX/TX start/stop cycles with simulated RMT/GPTimer,
checking active-low reception, mark/space delivery, frame timeout, quiet-audio
ownership, internal TX allocation, unchanged carrier/duty and cleanup. It sends
no physical infrared commands.

```sh
cc -std=c17 -Icomponents/furi_hal tests/m5stick_s3/test_rotation.c -o test_rotation
./test_rotation
cc -std=c17 -Itests/m5stick_s3/spi_fake -Icomponents/furi_hal tests/m5stick_s3/test_cc1101_spi.c components/furi_hal/furi_hal_spi.c -o test_spi
./test_spi
cc -std=c17 -Itests/m5stick_s3/ir_fake -Itests/m5stick_s3/spi_fake -Icomponents/furi_hal -Icomponents tests/m5stick_s3/test_ir_hal.c components/furi_hal/furi_hal_infrared.c -o test_ir_hal
./test_ir_hal
```

The board test also covers Grove/IR power ownership in both acquisition orders,
and checks that releasing one owner cannot turn off the other owner's supply.

Chameleon protocol tests use independent upstream-format byte fixtures. They
cover notification fragmentation, concatenated frames, checksum corruption and
resynchronization, full 16-bit status, UID/ATQA/ATS bounds, Classic classification
and RAW bit-length encoding across the 255-bit boundary. The SPI test now also
requires SDK bus acquisition before any CC1101 CS assertion and checks release
on failed readiness/transfer, plus failed bus acquisition.

```sh
cc -std=c17 -Iapplications/main/nfc/chameleon tests/m5stick_s3/test_chameleon_protocol.c -o test_chameleon
./test_chameleon
```

Flash tests check sector bounds and integer overflow, failed reads/erases,
mount/release behavior, and that mount failure never triggers formatting.
The generated storage image is also extracted with ESP-IDF's independent
`fatfsparse.py`; every installed file is compared byte-for-byte with its source.
