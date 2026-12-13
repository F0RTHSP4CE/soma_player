# Integrated two-board player

Implemented 23 November 2026. The 51-station player and onboard cover storage
are installed on the connected boards. Previous diagnostic targets are retained.

| Board | Firmware target | Role |
| --- | --- | --- |
| ESP32-S3 N16R8 | `s3_player` (default) | Wi-Fi, MP3 playback, PCM5102A I²S, metadata, UART state |
| BTT TFT35-E3 V3.0 / STM32F207VCT6 | `btt_player` | Listening/Tuning UI, one push encoder, station covers |

## Wire and flash

Existing DAC wiring is unchanged: **GPIO5 BCLK, GPIO6 WS/LRCK, GPIO7 DIN**, common
GND, DAC SCK grounded. Keep the repaired DAC configuration jumper connections.
The UART uses **ESP32 GPIO13 RX / GPIO14 TX** and the BTT connector labeled RS232.

Viewed from the BTT rear with EXP connectors at the top:

| RS232 pin, left to right | Connect to |
| --- | --- |
| 1 RST | Leave disconnected |
| 2 RX2 / PA3 | ESP32 GPIO14 TX |
| 3 TX2 / PA2 | ESP32 GPIO13 RX |
| 4 GND | Common ground |
| 5 +5V | One regulated 5 V supply feed |

Do not connect a second 5 V feed to the BTT while powering it through this cable.
If using the ESP32's USB-derived 5Vin output, verify the IN-OUT jumper and voltage,
and do not connect an external 5 V supply to that header while USB powers it.
See [bring-up wiring](btt-ui-poc.md) for ST-Link and power details.

Existing local `include/wifi_credentials.h` is retained as an optional initial
fallback. Wi-Fi is now configurable over the ESP32's USB serial connection and
stored in its NVS flash. No Wi-Fi setup screen, settings menu, touch input or
second encoder is implemented.

```sh
# ESP32: its COM/UART USB port
pio run -e s3_player -t upload --upload-port /dev/cu.YOUR_S3_PORT
pio device monitor -b 115200 --port /dev/cu.YOUR_S3_PORT

# Display: one-time bootloader + application installation with ST-Link
pio run -e btt_bootstrap -t upload

# Subsequent display updates: the same ESP32 USB port
pio run -e btt_player -t upload --upload-port /dev/cu.YOUR_S3_PORT
```

`pio run` now defaults to `s3_player`. On this machine use
`/Users/andrey/.platformio/penv/bin/pio` if needed. Close the serial monitor before
uploading. The existing tone and bring-up targets can still be flashed explicitly
for isolated diagnostics; they do not implement the integrated player protocol.
See [display updates](display-updates.md) before the first installation. The new
display application is relocated to `0x08010000` and requires the resident
bootloader; its binary must never be programmed at `0x08000000` on its own.

## USB Wi-Fi setup

Use the **ESP32 USB COM/UART port used for flashing**, at **115200 baud, 8N1**.
This is separate from the display's RS232 link. No touchscreen, encoder keyboard,
phone, access point or extra application is needed. Open a serial terminal with
**local echo disabled**; firmware echoes commands/SSID and masks the password.
Wait for `USB Wi-Fi console ready` before typing after opening the port or resetting.
Press Enter to enter terminal mode. It prints `Type help for commands list` and
pauses diagnostic output until the `exit` command. Playback continues while using
ordinary terminal commands. Outside terminal mode, player statistics print every
three seconds, including Wi-Fi signal strength as `RSSI=-60dBm`; each diagnostic
line is followed by `Press enter to enter terminal`.
CR, LF and CRLF input line endings are accepted. USB terminal output uses CRLF (`\r\n`),
including audio-library diagnostics; existing CRLF is preserved without adding
an extra CR. Internal ESP32/display UART messages remain LF (`\n`) terminated.
Backspace edits; Ctrl-C or Escape
cancels entry. Audio pauses during interactive setup or scanning and resumes when
setup ends. Scanning briefly disconnects the station, scans while idle, and
reconnects the existing profile automatically.

```sh
pio device monitor -b 115200 --port /dev/cu.YOUR_S3_PORT
```

Type `wifi` and press Enter. At `SSID:` enter the network name without surrounding
quotes. Then enter the password at its masked prompt and press Enter. Leading and
trailing spaces are preserved. SSIDs are 1–32 bytes. Protected-network passwords
are 8–63 bytes or a 64-digit hexadecimal PSK; an empty password selects an open
network. Supplying a password requires a protected AP; only an explicitly blank
password permits an open AP. The radio supports 2.4 GHz personal/open networks; this flow does not
configure enterprise identities/certificates or captive-portal logins.

The ESP32 tries the new credentials for about 22 seconds. It saves them only after
association and an IP address are obtained. A failed/cancelled trial leaves the
previous profile intact and reconnects to it automatically. Wi-Fi association
success does not verify internet access; stream errors remain visible separately.
Passwords are never printed by the firmware, returned by `status`, or sent to the
display board. Ordinary audio/network logs are suppressed throughout terminal mode.

| Command | Action |
| --- | --- |
| `help` | Show commands and editing instructions |
| `exit` | Leave terminal mode and resume diagnostics |
| `wifi` | Enter SSID and masked password, connect, then save on success |
| `scan` | List up to 16 strongest nearby network observations, signal and security |
| `status` | Show connection, current profile name/source, IP and signal; no password |
| `save` | Save the already-working connection, including an initial compiled fallback |
| `reconnect` | Reconnect using the current profile |
| `cancel` | Cancel an in-progress connection/scan; Ctrl-C/Escape also cancel text entry |
| `forget` | Ask for `YES`, then forget the saved profile and disable compiled fallback |

A saved profile overrides the optional compiled fallback on subsequent boots.
`forget` stores an explicit unconfigured marker so old compiled credentials do not
silently reconnect. Type `wifi` to configure again. Profile writes use one NVS
blob with format/bounds validation and readback verification. Settings are stored
in normal device flash, without application-level encryption; normal firmware
uploads preserve them unless NVS is erased.
The ESP32 also remembers the last confirmed station in the `station` NVS key.
It saves the stable station ID on confirmation, skips unchanged saved selections,
and restores it before playback starts. Browsing tuning candidates does not save
them. Missing or obsolete IDs fall back to the compiled startup station.
Volume is not saved: every boot uses the compiled startup volume (10%).
If credentials are absent, both boards remain responsive: the display says
`USB serial: type wifi`; an active session shows `USB SETUP`.

## Encoder behavior

- Boot connects Wi-Fi and starts the last confirmed station automatically at
  **10%** software volume, falling back to Groove Salad when no saved station is
  available. Compile-time defaults are in `include/StationPresets.h`.
- Turn while listening to adjust volume, clamped 0–100. Slow turns use 1% steps;
  faster turns use 3%, 5%, or 10%. The first detent after a pause or direction
  reversal stays at 1%. Tuning always moves exactly one station per detent.
  Zero is mute. The existing audio adapter applies its fixed-point gain precision.
  The volume readout stays at the right of the Listening header, with playback
  status shifted left. Rotation opens a bordered volume popup centered on the screen,
  with a three-pixel screen-background gutter outside its amber frame;
  its 25-segment linear meter uses quarter-segment fills so every 1% step, including
  a reversal, has visible feedback. It disappears three seconds after the last
  volume adjustment, restoring the covered artwork and track text. Entering Tuning closes the popup.
  Only changing bar edges are patched while the popup is visible.
- Press once to enter Tuning; turn to browse all **51 compiled SomaFM stations**.
  The original four presets remain first, followed by the remaining catalog order.
  The tuning counter shows 01–51 and wraps in both directions.
- The candidate's cover, title, artist and description are shown. The audible
  station continues playing until confirmation.
- Press again to select the candidate and return to Listening. Confirming the
  already selected station does not reconnect it. Ten seconds idle cancels tuning.
  A short black bar at the bottom of the amber header shrinks over those ten
  seconds and refills whenever encoder activity resets the timeout. Only its
  changing edge is drawn. In both views, footer instructions `TURN` and `PRESS`
  are amber, while their actions remain white.
- Rotation uses a full-detent quadrature decoder: it uses the board’s confirmed `11` A/B
  phase (`SOMAPLAYER_ENCODER_DETENT_STATE=3`), emits only on complete cycles back
  to that phase, cancels contact bounce/partial reversals, and discards invalid
  two-bit transitions. This replaces accumulated edge-count division, which could
  produce phase-dependent timing and reversal dead bands. No runtime calibration
  menu is required. A startup sample between detents is ignored until the first
  known resting phase, without changing the configured detent boundary.
- The encoder direction is compile-time `SOMAPLAYER_ENCODER_DIRECTION=-1` in
  `btt_player` (the user's current setting); flip the sign only if physical
  clockwise movement is reversed.
- Connection and stream recovery are automatic. After UART link loss, ESP32 audio
  continues and UI input is ignored until authoritative player state returns.

Volume acceleration uses the time between completed detents of the same direction:

| Interval | Volume change per detent |
| --- | ---: |
| More than 150 ms | 1% |
| More than 75 ms, up to 150 ms | 3% |
| More than 35 ms, up to 75 ms | 5% |
| Up to 35 ms | 10% |

`VolumeAcceleration` resets when entering/leaving tuning or losing the player
link. A 64-event, lock-free ISR-to-loop queue preserves each detent's direction
and microsecond timestamp, so redraw delays cannot distort speed detection or
merge reversals. Volume clamps are applied in event order. Tuning bypasses
acceleration entirely. `encoderQueueDropped` records any input-queue overflow;
the trace reader includes it in its snapshot. Encoder detent phase/filtering
remains the fixed `11` implementation.

The first reversal investigation captured a clean test, and the user confirmed
numeric volume changed on its first reverse click. Partial meter fills were added
because the original bars changed only at 4% boundaries. That did not establish
the cause of the intermittent encoder problem.

The [recurrence capture](encoder-skip-recurrence.json) then exposed the decoder
fault: its boot-learned boundary was **00**, while the actual mechanical rests
were **11**. It reported movement at 00 mid-cycle and dropped the first complete
cycle after direction changes, with zero invalid A/B transitions. The fix keeps
the mechanical phase configured as 11 independently of the sampled startup state.
It synchronizes at the first 11 if boot occurs mid-turn. The host regression test
reproduces the old skip with a 00 boundary, replays the exact failing edge sequence
with the fixed boundary, and covers startup at all electrical states followed by
repeated reversals. Player and bring-up builds both passed; the fixed player was
flashed through ST-Link. Clockwise direction remains the user’s `-1` setting.

The normal display build retains a small RAM encoder trace for recurrence:
`python3 scripts/read_encoder_trace.py` reads the last 256 IRQ observations and
a UI snapshot through ST-Link, after leaving the knob at rest. It records raw
A/B states, timestamps, decoded steps, invalid transitions, and applied net
movement. The trace header now reports the configured mechanical detent phase. See [the diagnostic capture](encoder-trace.json). The trace adds no
screen or serial messages and does not change detent filtering.

The display follows the approved [screen design](design/README.md) with bundled
station covers and [native-size antialiased fonts](ui-fonts.md), with an optional
classic bitmap renderer. Tuning uses the same content layout as Listening:
a 128×128 candidate cover at x=16/y=56, station name and track metadata to its
right, and a full-width description below. The station list has been removed.
The amber SELECT STATION header, station counter, shrinking timeout bar and
TURN Browse / PRESS Confirm footer distinguish Tuning. There is no volume
meter in Tuning. Touch chip-select is held
inactive. Hardware FSMC drives the LCD; the [earlier timing measurements](display-performance.md)
describe the original four-cover renderer, before external artwork and field caching.

Dynamic text is composed in a reusable **48,384-byte RGB565 scratch canvas** and
copied to the LCD as completed rectangles. Taller fields use multiple horizontal
bands of the same canvas, with no extra memory allocation. There is no clear-on-LCD step before
the new text. Each field caches its visible wrapped text and style; unchanged
fields cause no LCD writes. Title, artist, status, stale badge, station name,
tuning labels, station descriptions, footer, and volume percentage
update independently.
Changes to hidden/truncated text also do not redraw the field.

The volume scale appears only in its temporary popup; the header readout remains
visible while listening. Metadata updates do not paint through the popup, and
dismissing it restores covered artwork and text with completed field blits. Volume bars
update only where their colors change. Covers overwrite the previous
cover directly and redraw only when the displayed station/view changes. The
screen is cleared only at initial paint or when changing between Listening and
Tuning, rather than for station changes, metadata refreshes, or link recovery.
Metadata age is checked once a second, without repainting unchanged fields.
This scratch canvas is separate from the 32 KiB artwork cache; total static RAM
is 107,280 bytes of 131,072 (including LEDs, encoder trace and event queue). A full-screen 480×320 RGB565 framebuffer is not used.

All 51 station descriptions are compiled from the saved official catalog into
`include/StationDescriptions.generated.h`; they require no runtime request or
UART transfer. Listening uses a three-line paragraph across the screen at
x=16/y=210. Volume is shown in the header and in the temporary centered popup.
The 448×76 description area fits up to three lines of the 24-pixel font, with
two-pixel line spacing, on both Listening and Tuning.
The lower divider is at y=288. Descriptions use muted teal (`RGB565 0x7616`) on both
screens, distinct from white titles and grey artists. Longer descriptions are ellipsized to fit. Title and
artist retain their existing positions.

Playback status is shown only in the header. The duplicate main-area status line
has been removed, leaving a 16-pixel gap below the station-name field and a
12-pixel gap between the title and artist fields with native fonts. Song titles
measure their actual wrapped text: one line uses 24 pixels, two use 48, with the
artist and stale badge shifting up by 24 pixels for a single-line title. Popup
restoration also clears the background gap above the description.

Both headers include a cached four-bar Wi-Fi indicator at x=436/y=10, in the
top-right corner. Volume and the tuning counter sit to its left. One bar represents signal below
−80 dBm, two −80 to −71, three −70 to −61, and four −60 dBm or stronger.
Disconnected Wi-Fi or loss of the player link displays a slash through the bars.
Unknown/missing RSSI displays inactive bars. The ESP32 refreshes RSSI in its
one-second state broadcasts; unchanged signal levels cause no indicator redraw.

Tuning shows the candidate description across the screen at x=16/y=210,
using the same pixel-width wrapping as Listening. With the native fonts, title
is at x=152/y=86 and artist at x=152/y=122 for one-line titles or y=146 for two.
The stale badge sits below the artist at x=152/y=170 or y=194 respectively. Descriptions
appear as soon as the candidate changes, independently of metadata loading.

[On-device redraw checks](ui-redraw-checks.json) passed all 14 cases, including
artist-only updates, shorter/cleared labels, status transitions, single-bar volume
changes, station changes without full layout redraw, and unchanged-update no-ops.
The updated normal display firmware was installed after the checks. The checks
establish LCD write isolation, rather than a human visual flicker assessment.

## Encoder illumination

The four under-encoder WS2812 RGB LEDs now provide four automatic effects:

- **Normal playback:** all four slowly blend between two colors extracted from
  the current station's cover, over a 60-second cycle. Monochrome covers may
  produce a steady glow.
- **Connecting, buffering, retry, or lost player link:** synchronized amber
  breathing over three seconds.
- **Tuning:** a softly crossfading chase around the four LEDs, one revolution
  every 1.5 seconds, using the highlighted station's cover color.
- **Volume adjustment:** a four-segment meter for 1.5 seconds after rotation.
  Each LED represents 25%, with a proportional partial segment; green progresses
  to amber/red at higher levels. Zero volume leaves all four off during the meter.

Priority is volume feedback, then tuning, then buffering/connection status, then
station ambience. When an override ends the appropriate underlying effect returns
without changing the display, playback, or encoder behavior. Peak channel duty
remains 48/255 (about 19%).

`StationLedThemes.generated.h` stores two normalized accent colors per station,
prepared from the same official cover images as the artwork pack. Preparation
prefers visible saturated regions over black/white backgrounds, with a neutral
fallback for monochrome covers. [Palette records](../assets/stations/led-themes.json)
identify the image and selected colors. LED updates never read artwork or fetch
network data. Regenerating these themes does not change the installed artwork
pack's bytes or catalog ID order.

PC7 is driven by TIM3 channel 2 (AF2), with an 800 kHz PWM bitstream. TIM3 update
requests feed CCR2 through DMA1 stream 2/channel 5. At the board's clock settings,
the timer runs at 60 MHz with 75 ticks per bit: 24/48 high ticks encode zero/one.
Frames contain four GRB pixels plus a 320 us low reset tail. A low first period
keeps register setup from stretching the initial data pulse. The driver reserves
TIM3 and DMA1 stream 2; the existing SPI3 artwork reader uses blocking SPI, and
USART2 uses interrupts, so neither currently uses this DMA stream.

LED transmission does not disable interrupts or busy-wait for bit timing. The
main loop checks the animation every 30 ms and sends a frame only when any pixel
changes. The encoder and UART remain active during DMA transmission. Effect
colors and timing are defined in `include/KnobLedAnimation.h`; cover accent colors
are normalized to the same brightness limit during asset generation.

The [board LED wiring reference](https://github.com/ns96/BTuino#ws2812) identifies
four LEDs on PC7. Timer/DMA mapping follows ST's
[RM0033 reference manual](https://www.st.com/resource/en/reference_manual/cd00225773.pdf).

The host effect/packet tests passed with sanitizers, covering effect priority,
breathing/chase timing, partial volume segments, per-LED GRB data, all 51 palettes,
and brightness limits. After flashing normal
`btt_player`, [runtime checks](knob-led-runtime.json) observed healthy completed DMA
transfers, bounded per-LED colors, zero DMA errors, correct timer/DMA/GPIO
configuration, and continuing UART player-state updates. These are controller
checks, not visual or oscilloscope verification of the LEDs.

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude \
  tests/player/test_knob_leds.cpp -o /tmp/somaplayer-knob-led-tests
/tmp/somaplayer-knob-led-tests
# Read-only ST-Link check; installed player must match local btt_player ELF.
python3 scripts/check_knob_led_runtime.py
```

## Metadata and audio scheduling

The playing stream requests ICY metadata with `Icy-MetaData: 1`. The HTTP source
uses `icy-metaint` to strip the length byte and padded metadata blocks before MP3
decoding. `StreamTitle` is split at the first ` - ` into artist/title; text without
that separator is displayed entirely as the title. Quote characters inside song
names are preserved, and field truncation preserves UTF-8 boundaries.

Each title is queued at its compressed-audio byte offset. Publication follows the
current decoded MP3 frame, not the socket prefetch position, with an additional
delay for the I2S DMA queue (about 47 ms at 44.1 kHz). Updates wait through startup
and refill muting. Timing is approximate within an MP3 frame, DMA scheduling and
the existing one-second UART update cadence. The first stream title may appear
after playback starts, once its marker is reached. Reconnecting clears the queue;
switching stations prevents old markers from updating the new station.

While usable stream metadata owns the playing station, HTTPS polling for that
station stops and late HTTPS replies cannot replace stream-timed titles. Unchanged
ICY titles remain fresh while playback continues: a zero-length ICY block means
no change. An explicitly empty title permits JSON fallback. The queue holds 32
updates; overflow falls back to JSON for that connection without interrupting audio.
Streams that never supply usable ICY titles also leave JSON fallback available.

For tuning previews and fallback, the ESP32 gets
`https://somafm.com/songs/<station-id>.json` and uses **songs[0]**. Separate title
and artist fields are validated against the root station ID; empty history,
malformed feeds and missing fields have explicit unavailable fallbacks.
Only the playing and highlighted stations are fetched. JSON refresh is every 15
seconds with a 30-second failure backoff. The UI waits 500 ms after the last tuning motion
before requesting a preview, refreshes its preview lease every five seconds, and
uses station/request IDs to reject superseded responses. Preview leases expire
after seven seconds if the UI stops refreshing. Late fetches update only the
correct station cache, and cannot retune playback. Cache entries become `stale`
after 60 seconds, on lookup failure, or while Wi-Fi is disconnected.

MP3 decoding/I²S runs in a priority-2 task on core 1; metadata HTTPS runs separately
on core 0 at priority 1. Arduino's main loop serves UART, so an HTTP connection
attempt does not block status/control messages. HTTP connection setup still has
bounded timeouts inherited from the POC; a station change during setup can take
several seconds to reach the audio task. The UI shows Connecting while waiting.
All 51 station IDs and names come from SomaFM's official `channels.json` snapshot.
The standard station `.pls` files supply four explicit 128 kbps MP3 relay URLs
per station, generated into `include/StationStreams.generated.h`. This avoids
assuming every station uses an identical hostname/path. HTTP audio transport and
DNS fallback are retained from the hardware-confirmed POC. All 51 streams passed
a host HTTP 200 / short MP3 decode check; see [results](station-stream-checks.json).

The integrated player uses a 64 KiB compressed-audio ring in PSRAM (internal RAM
fallback). It waits for 48 KiB, about 3.1 seconds at 128 kbps, before starting the
decoder. The first 200 ms of decoded samples are sent as silence to let MP3
synchronization settle; sound is released only with at least 32 KiB still queued.
The UI shows **Buffering stream...** during this phase. This replaces the library
buffer's initial single socket read, which could start playback with just one
short packet. Audio reads during playback consume the ring only; socket reads
are nonblocking. Volume changes cannot override the startup mute.

If the reserve drops below 8 KiB, queued sound is cleared and the decoder pauses
while the buffer refills to 48 KiB, then warms up muted again. A closed connection
or a 12-second fill/warmup timeout triggers the existing five-second relay retry.
When startup or refill warmup completes, PCM output fades from silence to the
selected volume over 500 ms. The envelope advances only for stereo frames
accepted by I2S, so decoder retries cannot speed up the fade. Both channels use
the same envelope; the displayed volume remains the selected target throughout.
Station changes and Wi-Fi loss discard the old reserve. Startup buffering adds
latency before sound; it cannot prevent interruptions from sustained network loss.

HTTPS verifies SomaFM using the bundled **USERTrust RSA root** in
`include/SomaFmCa.h`. SNTP supplies certificate-validation time automatically
through pool.ntp.org / time.google.com; no configuration screen is involved. If
SNTP or HTTPS fails, audio continues and metadata remains loading/unavailable.
There is no insecure-TLS fallback. The metadata body is capped at 16 KB and JSON
memory at 8 KB. UTF-8 title/artist strings are truncated on valid codepoint
boundaries to 80/56 bytes. Both font renderers display ASCII; unsupported Unicode
codepoints render as `?`.

## Station art

All **51 official station covers** from `assets/stations` are resized to 128×128
RGB565 and installed in the display's onboard SPI flash. No runtime image download,
SD card, or artwork transfer over UART is required. `StationArtwork.cpp` reads the
selected image through SPI3 into one 32 KiB RAM cache; volume and metadata redraws
reuse it. The same image is subsampled for the 64×64 tuning preview.

The generated `assets/stations/artwork.bin` contains a 4 KiB header/checksum table
and 51 raw images: **1,675,264 bytes total**. The header includes dimensions, count,
and a SHA256 of ordered station IDs so a mismatched catalog is rejected. Each
loaded cover is checked against its CRC32; missing/corrupt artwork uses the existing
SOMA fallback. The installer also checks the complete payload CRC and reads every
installed byte back for a SHA256 comparison. See [installation results](artwork-install-results.json).

To refresh the catalog and originals, regenerate the assets, and install:

```sh
python3 scripts/download_stations.py
python3 scripts/generate_station_art.py
pio run -e btt_player -e btt_art_installer -e s3_player
python3 scripts/install_station_art.py --run
pio run -e s3_player -t upload --upload-port /dev/cu.YOUR_S3_PORT
```

The download script expects 51 unique stations and records original image hashes,
source URLs, playlist URLs, and relay URLs in `assets/stations/manifest.json`.
Pillow is needed only when generating; normal builds use the generated catalog
headers and do not require image tools. The asset pack must be installed once on
a new board. Ordinary SWD player firmware updates preserve external flash artwork.

The installer checks the STM32 device and SPI JEDEC ID, backs up MCU firmware and
the affected external-flash region to `/tmp`, erases only the pack's region, writes
the catalog header last, verifies every byte, and restores normal `btt_player`.
It leaves the rest of the 8 MiB chip untouched. An interrupted installation is
recovered by rerunning the installer. Backup paths are recorded in its result JSON.

The display also has a separate **8 MiB onboard SPI NOR flash**, confirmed on the
connected board on 23 November 2026: JEDEC ID **0x684017** (BoyaMicro, BY25Q64
family), identical across three reads. SPI3 uses PB5 MOSI, PB4 MISO, PB3 SCK,
and PB6 CS. Probe clock was 1 MHz; status register was 0x00. Capacity is derived
from the JEDEC density byte; no destructive capacity test was performed.
See the [captured hardware result](external-flash-probe.json) and
[board SPI flash wiring reference](https://github.com/ns96/BTuino#w25q64-flash).

All 51 cover pixels need **1,671,168 bytes (1.59 MiB)**, about 20% of this chip.
The asset pack, uploader, and runtime SPI rendering path are now implemented.
The separate identification probe does not write, erase, or format storage.

`btt_player` now probes once at startup and leaves its result in RAM for ST-Link:

```sh
# Build first; --run backs up MCU firmware to /tmp, installs normal btt_player,
# reads the result through SWD, and leaves the player running.
pio run -e btt_player
python3 scripts/inspect_display_flash.py --run --json docs/external-flash-probe.json

# Read again without flashing; the running player must match the local ELF.
python3 scripts/inspect_display_flash.py --read
```

## UART contract

Newline-delimited JSON, **115200 baud, 8N1**, version `v:1`, one writer per MCU.
Maximum frame buffer is 1,024 bytes including framing space; malformed/NUL/oversized
input is discarded through the next newline. This replaces the earlier 512-byte
draft. Titles/artists are bounded so even worst-case JSON escaping fits. BTT UART
RX is buffered to 4 KB for display redraws. Input is not forwarded to the USB log.

Requests carry nonzero unsigned `id` values:

```json
{"v":1,"type":"get_state","id":1}
{"v":1,"type":"volume","id":2,"value":42}
{"v":1,"type":"preview","id":3,"station":"dronezone"}
{"v":1,"type":"select","id":4,"station":"dronezone"}
{"v":1,"type":"cancel_preview","id":5}
```

Volume and select receive `ack` or `error` with the same ID. They set absolute state,
so retries do not toggle or apply a delta twice. UI coalesces volume changes and
sends the latest value at most once per 50 ms, including while rotation continues,
instead of waiting for a quiet interval. It retries unacknowledged volume/select up to three transmissions, one
second apart, then requests state. Station IDs and volume types/ranges are checked.
`preview` replies with `track` and its request ID; `get_state` replies with state
and active track. `cancel_preview` acknowledges cancellation. Legacy versioned
ping/pong remains available for diagnostics.

State is broadcast every second and on accepted state-changing commands:

```json
{"v":1,"type":"state","revision":8,"station":"groovesalad","volume":42,"status":"playing","wifi":true,"rssi":-77}
{"v":1,"type":"track","id":0,"station":"groovesalad","metadata":"fresh","age":1200,"title":"Example title","artist":"Example artist"}
{"v":1,"type":"track","id":3,"station":"dronezone","metadata":"loading","age":0,"title":"","artist":""}
```

`track.id=0` means active-station metadata; a nonzero ID belongs to a preview.
The optional `state.rssi` is signal strength in dBm, or `null` when disconnected.
It refreshes independently of state revision. Older display firmware ignores it;
new display firmware accepts packets without it and shows unknown signal.
Metadata states: loading, fresh, stale, unavailable. Playback states: starting,
wifi, wifi_setup, connecting, buffering, playing, retry, credentials, error. An ACK confirms
command acceptance; `playing` means the prebuffer and muted decoder warmup have
completed and software mute is released. It does not confirm physical audibility.
The UI considers six seconds without a valid state to be link loss. UI restart
cancels any abandoned preview and requests authoritative state. Startup defaults
are compiled in; station/volume changes are not persisted across ESP32 power
cycles. Wi-Fi settings are persisted separately through the USB console.

## Validation and hardware check

Both integrated targets compile with the pinned framework/library versions. The
retained `s3_i2s_poc` and `btt_ui_poc` targets also compile after the shared display
blit addition. Build measurements:

| Target | Flash | Static RAM |
| --- | --- | --- |
| s3_player | 1,015,573 bytes | 55,876 bytes |
| btt_player | 61,772 bytes of 262,144 | 107,264 bytes of 131,072 |

Task stacks, TLS and decoder allocations are additional runtime heap use on ESP32.
The 64 KiB audio reserve is also allocated at runtime, preferably in PSRAM.
A host TLS handshake using only the bundled root verified SomaFM's live chain.

Host tests exercise framing overflow/NUL recovery, encoder volume bounds/station
wrapping/idle cancellation, rejection of stale or misidentified preview replies,
first-song parsing, empty/wrong-station/malformed feeds, UTF-8 truncation and
worst-case escaped packet size:

```sh
c++ -std=c++17 -Wall -Wextra -Werror -Iinclude \
  -I.pio/libdeps/s3_player/ArduinoJson/src \
  tests/player/test_player.cpp -o /tmp/somaplayer-player-tests
/tmp/somaplayer-player-tests
```

The detent decoder also has a standalone host regression test covering exact
emission phase in both directions, the first detent after reversal, partial-turn
cancellation, contact bounce, invalid transitions and all four resting phases:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude \
  tests/player/test_encoder.cpp -o /tmp/somaplayer-encoder-tests
/tmp/somaplayer-encoder-tests
```

Audio startup tests cover a short first packet followed by a gap, prefill and
warmup thresholds, low-water recovery, timeouts/counter rollover, and byte order
across a full/wrapped ring. They compile the actual ring implementation against
a host network substitute and run with address/undefined-behavior sanitizers:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -Iinclude -Isrc/player -Itests/audio/support \
  tests/audio/test_buffering.cpp src/player/BufferedAudioSource.cpp \
  -o /tmp/somaplayer-buffer-tests
/tmp/somaplayer-buffer-tests
```

ICY framing/timeline tests cover split TCP packets, zero and maximum-size blocks,
quoted/empty/malformed titles, truncated connections, exact MP3 byte preservation,
metadata prefetch, DMA delay, queue overflow/reset and counter rollover:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude \
  tests/audio/test_icy.cpp -o /tmp/somaplayer-icy-tests
/tmp/somaplayer-icy-tests
```

The [ICY validation record](icy-metadata-tests.json) covers these host checks,
clean FFmpeg decoding of stripped live-stream audio, and on-device publication
of stream titles while PCM playback continued. The hardware check also observed
user-operated station/volume changes; a natural song boundary was not waited for.

The full-catalog change passed the player, encoder, audio-buffering, and artwork
host tests, including the artwork/buffer sanitizers. Both integrated firmware
builds and the temporary artwork installer build passed. Both boards were flashed.
The external-flash pack passed complete byte comparison and matching SHA256 after
installation. The running UI accepted all 51 entries and loaded its initial cover
with zero read/CRC failures.

ESP32 startup logs confirmed PSRAM buffering, muted decoder warmup, and I²S
playback of Groove Salad followed by a selection of SF Police Scanner (a newly
added station). Observed statistics reported advancing PCM sample counts,
55–64 KiB compressed reserves, and zero DMA-starvation events. See the
[runtime record](player-catalog-runtime.json). All 51 streams separately passed
host HTTP/MP3 checks; they were not all individually listening-tested on hardware.

Display benchmark results in `display-performance.md` describe the earlier four
internal-flash images. The new SPI image cache adds a read/CRC check on a station
change; repeated volume and metadata redraws reuse the cached image. Confirm
cover appearance, encoder feel, title/artist updates, and audible startup/recovery
on the assembled player; these qualitative checks are not established by logs.

Catalog/artwork tests validate every one of the 51 packed images against its CRC,
the catalog digest, relay mappings, and corrupt/mismatched header rejection:

```sh
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude \
  tests/player/test_artwork.cpp -o /tmp/somaplayer-artwork-tests
/tmp/somaplayer-artwork-tests assets/stations/artwork.bin
python3 scripts/verify_station_streams.py  # ffmpeg required; short samples stay in RAM
```

Text-layout/cache host tests and the hardware redraw regression check:

```sh
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude \
  tests/player/test_ui_fields.cpp -o /tmp/somaplayer-ui-field-tests
/tmp/somaplayer-ui-field-tests
pio run -e btt_player -e btt_render_check
python3 scripts/check_ui_redraws.py --run
```

The hardware checker backs up MCU firmware, temporarily runs scripted UI updates,
reads counters through ST-Link, and restores normal `btt_player` on success (the
previous MCU image on failure). It never writes the external artwork flash.

Volume acceleration tests cover speed thresholds in both directions, a precise
first reverse detent, pauses, microsecond rollover, limits, unaccelerated tuning,
batched event timestamps, and queue wrap/full/concurrent producer-consumer order:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -pthread -Iinclude \
  tests/player/test_volume_acceleration.cpp -o /tmp/somaplayer-volume-accel-tests
/tmp/somaplayer-volume-accel-tests
```

These tests, the captured encoder regression, and existing player/protocol tests
passed. The normal display firmware was flashed after a successful build. Startup
checks confirmed the `11` detent phase, zero queued-input drops, and continuing
UART/LED operation; see [snapshot](volume-acceleration-runtime.json). Actual knob
feel at each speed remains a physical check.


USB console validation passed on the connected ESP32: masked/invalid password
entry, Ctrl-C cancellation, cancellation of Forget confirmation, saving the
working profile, network scanning, rollback after a nonexistent-network trial,
and saved reconnection plus buffered playback after reset. No real password was
read or typed by the test. The final authentication policy also passed a saved
profile reconnection/status check. See [results](usb-wifi-console-tests.json).
The terminal port is closed after testing so it can be reopened in Minicom.

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude \
  tests/player/test_usb_wifi.cpp -o /tmp/somaplayer-usb-wifi-tests
/tmp/somaplayer-usb-wifi-tests
```

The optional live test uses the ESP32 serial port exclusively, saves the current
working network, briefly tries a generated nonexistent network, and resets the
ESP32. Close other serial monitors first. It preserves the working profile and
records a summary without network names/passwords:

```sh
python3 scripts/test_usb_wifi_console.py --port /dev/cu.YOUR_S3_PORT --run
```

To check the three-second diagnostic interval, Enter/exit transitions with CR,
LF and CRLF, and silence while in terminal mode (without changing Wi-Fi settings):

```sh
python3 scripts/test_usb_terminal.py --port /dev/cu.YOUR_S3_PORT
```
