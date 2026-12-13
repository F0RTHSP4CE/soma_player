# Display firmware updates through ESP32 USB

Implemented and installed on the project boards on 25 November 2026. The
[validation record](display-update-tests.json) includes the combined ST-Link
installation, actual USB/UART flash programming and recovery from an invalid
application checksum. New/replacement displays still need the initial installation.

## One-time installation

Keep the existing UART wiring (ESP RX13/TX14, display USART2 PA2 TX/PA3 RX),
shared ground and display power. No new connections between the boards are needed.

1. Close Minicom or other serial monitors.
2. Install the ESP32 firmware, which includes the USB update bridge:

   ```sh
   pio run -e s3_player -t upload --upload-port /dev/cu.YOUR_ESP32_PORT
   ```

3. Connect ST-Link to the display's SWD interface one final time. Keep the existing
   regulated power arrangement; ST-Link's target-voltage reference is not another
   power feed.
4. Install the bootloader and relocated application together:

   ```sh
   pio run -e btt_bootstrap -t upload
   ```

The bootstrap uploader builds the bootloader, validates both image vector tables,
combines them, checks the connected STM32 device ID and 256 KiB flash size, and
backs up its existing internal flash in the system temporary directory with a
`somaplayer-before-bootloader-*` directory name.
It then programs and verifies the combined image. Station artwork and ESP32 NVS
settings are outside that programming operation.

To prepare the combined artifact without accessing hardware:

```sh
pio run -e btt_player
~/.platformio/penv/bin/python scripts/bootstrap_display.py \
  --app .pio/build/btt_player/firmware.bin --prepare-only
```

The output is `.pio/build/btt_player/firmware-bootstrap.bin`, programmed at
`0x08000000`. The ordinary `firmware.bin` is an application for `0x08010000`;
it cannot replace the combined artifact during initial installation.

## Routine updates

After initial installation, connect only the existing ESP32 USB cable:

```sh
# Display
pio run -e btt_player -t upload --upload-port /dev/cu.YOUR_ESP32_PORT

# ESP32
pio run -e s3_player -t upload --upload-port /dev/cu.YOUR_ESP32_PORT
```

If exactly one known CH343 USB-UART interface is present, the display upload script
can detect it without `--upload-port`. Explicit selection is preferable with
multiple devices. On this machine `pio` is `~/.platformio/penv/bin/pio`.

The display uploader validates the sealed image before opening USB, enters the
ESP32 console and requests `update-display`. The ESP32 pauses playback and lends
its existing UART to the bootloader. The display application uses a backup-register
request and a software reset to enter the resident loader. Transfer progress and
verification results print in the PC terminal; normal console diagnostics remain
suppressed during the session. Once the display reports successful programming,
the bridge closes and playback reconnects with its normal buffer/fade-in sequence.

The terminal session remains open at `soma>` afterward; use `exit` to return to
periodic diagnostics. Close the uploader before reopening Minicom.

## Flash layout and integrity

| Region | Address | Size |
| --- | --- | --- |
| Resident STM32 bootloader | `0x08000000` | 64 KiB, sectors 0–3 |
| Display application | `0x08010000` | Up to 192 KiB, sectors 4–5 |
| Application manifest | Application offset `0x200` | 32 bytes |
| External staging header | SPI flash `0x200000` | One 4 KiB sector |
| External staged application | SPI flash `0x201000` | Up to 192 KiB |

The station artwork currently ends below external address `0x200000`. The update
writer rejects erases/writes outside its staging area; it never erases the whole
SPI chip or changes status/protection registers. Only the identified 8 MiB chips
are accepted. Internal erasure is restricted to application sectors 4–5.

The manifest identifies this display board, its application address and length,
and its CRC32. Its vector table must contain a valid RAM stack pointer and an
application Thumb reset address. The PC seals and validates these fields after
linking. The loader checks them again in staging, plus a whole-file CRC and flash
readback. Only then does it commit the staging header and erase internal flash.

The staging header magic is written last. Its pending/installed state allows a
reset during internal programming to retry from the complete external image.
The installed application is verified before it is entered; a bad application
stays in the loader. Updates protect against accidental corruption and interruption;
they are not a signed-image authentication mechanism.

## Recovery

- Interrupted upload before commit: the previous application remains intact.
  Retry the upload. An abandoned bridge session times out after two minutes and
  attempts to run the current valid application.
- Power loss after commit or during internal programming: restore power. The
  bootloader verifies the external image and retries installation automatically.
- Application that passes its checksum but crashes: hold the encoder button
  while powering the display on, release it, then run the normal USB upload. This keeps the
  loader listening even when the application cannot handle the update command.
- The loader also listens for one second before starting a valid application.
  A `SPU1 HELLO` keeps it in the update session.

Both boards must be powered for the UART bridge to work. Recovery still needs
an ESP32 running the bridge firmware. Damage to the resident bootloader itself
requires SWD; routine uploads never write that region.

## Legacy SWD helpers

The old benchmark/redraw/artwork installer helpers program temporary firmware at
`0x08000000`. They now reject relocated player binaries before programming,
rather than overwrite the resident loader or restore an application at the wrong
address. Their read-only RAM inspection modes remain usable with matching ELFs.
Do not run a legacy direct-address upload to maintain a bootloader installation.

## Validation

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude \
  tests/player/test_firmware_update.cpp -o /tmp/somaplayer-firmware-update-tests
/tmp/somaplayer-firmware-update-tests
~/.platformio/penv/bin/python tests/player/test_display_uploader.py
pio run -e btt_bootloader -e btt_player -e s3_player
```

The C++ tests run the actual staging/install engine with bounded NOR/internal
flash backends, including torn writes/erases, interrupted reception, power loss
during each installation step, CRC/board/vector rejection, duplicate blocks and
idempotent installation. The Python uploader is exercised against that same C++
engine using a real sealed UI image; the test deliberately loses a block ACK and
compares the programmed bytes with the original file. It also checks image sealing
and the legacy SWD address guard.

On the physical display, the tests installed the combined image, uploaded a
changed sealed image over USB/UART, and compared the entire application readback.
The first 64 KiB remained byte-for-byte unchanged. Invalidating only the internal
application checksum and resetting the display triggered automatic restoration
from its staged image, again checked by full readback. The normal application was
then restored over USB. Delayed software bootloader entry and oversized-image
rejection passed; the artwork catalog remained ready with 51 stations and zero
read failures, and PCM playback resumed after the update session. The encoder-held
power-on path was not manually exercised, and physical power was not cut during
flash programming; those interruption points were covered by the portable tests.
