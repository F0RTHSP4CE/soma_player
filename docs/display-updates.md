# Display firmware updates through ESP32 USB

New or replacement displays need a one-time ST-Link installation of the resident
bootloader and application. Subsequent application updates use ESP32 USB.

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

## Artwork installation

The ST-Link artwork installer temporarily replaces MCU firmware at `0x08000000`
and restores the complete original MCU backup, including the bootloader, in its
cleanup step. See [station art](integrated-player.md#station-art). Keep the backup
path for recovery if power or the host process is interrupted.

## Validation

```sh
pio run -e btt_bootloader -e btt_player -e s3_player
python3 scripts/test_host.py
```

The portable update-engine tests cover torn writes/erases, interrupted reception,
power loss during installation, CRC/board/vector rejection, duplicate blocks and
idempotent installation. The Python uploader uses that engine and a real sealed
application to test lost-ACK retransmission and byte-for-byte programmed output.
Physical power interruption and encoder-held recovery require hardware checks.
