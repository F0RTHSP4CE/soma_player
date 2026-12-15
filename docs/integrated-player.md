# Integrated two-board player

| Board | Firmware target | Role |
| --- | --- | --- |
| ESP32-S3 N16R8 | `s3_player` (default) | Wi-Fi, MP3 playback, PCM5102A I²S, metadata, UART state, HTTP control panel |
| BTT TFT35-E3 V3.0 / STM32F207VCT6 | `btt_player` | Listening/Tuning UI, one push encoder, station covers |

## Wire and flash

See [hardware wiring](hardware-architecture.md) for DAC, UART, power and ST-Link
connections. Wi-Fi is configured over ESP32 USB and stored in NVS. The ignored
`include/wifi_credentials.h` remains an optional first-boot fallback.

```sh
pio run -e s3_player -t upload --upload-port /dev/cu.YOUR_S3_PORT
pio device monitor -b 115200 --port /dev/cu.YOUR_S3_PORT

# One-time display installation with ST-Link
pio run -e btt_bootstrap -t upload

# Subsequent display updates through ESP32 USB
pio run -e btt_player -t upload --upload-port /dev/cu.YOUR_S3_PORT
```

Close the serial monitor before uploading. The display application is linked at
`0x08010000` and requires the resident bootloader. See [installation and recovery](display-updates.md).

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

Once Wi-Fi connects, open the player IP address in a browser to change the
station, volume, and EQ. The [web panel](web-panel.md) uses port 80 and shares
the player state with the encoder.

## Encoder behavior

- Boot connects Wi-Fi and starts the last confirmed station automatically at
  **10%** software volume, falling back to Groove Salad when no saved station is
  available. Compile-time defaults are in `include/StationPresets.h`.
- Turn while listening to adjust volume, clamped 0–100. Slow turns use 1% steps;
  faster turns use 3%, 5%, or 10%. The first detent after a pause or direction
  reversal stays at 1%. Tuning always moves exactly one station per detent.
  Zero is mute. The existing audio adapter applies its fixed-point gain precision.
  The volume readout stays at the right of the Listening header. An orange
  **EQ ON** indicator appears to its left when any band is above or below 0 dB.
  Rotation opens a bordered volume popup centered on the screen,
  with a three-pixel screen-background gutter outside its amber frame;
  its 25-segment linear meter uses quarter-segment fills so every 1% step, including
  a reversal, has visible feedback. It disappears three seconds after the last
  volume adjustment, restoring the covered artwork and track text. Entering Tuning closes the popup.
  Only changing bar edges are patched while the popup is visible.
- Tap the button to enter Tuning, then turn to browse all **51 compiled SomaFM stations**.
  The original four presets remain first, followed by the remaining catalog order.
  The tuning counter shows 01–51 and wraps in both directions.
- The candidate's cover, title, artist and description are shown. The audible
  station continues playing until confirmation.
- Tap again to select the candidate and return to Listening. Confirming the
  already selected station does not reconnect it. Ten seconds idle cancels tuning.
  A short black bar at the bottom of the amber header shrinks over those ten
  seconds and refills whenever encoder activity resets the timeout. Only its
  changing edge is drawn. In both views, `PRESS`, `HOLD` and `TURN` are amber in
  the footer, and their actions are white.
- Hold the button for **650 ms** to open the additional menu. Turn one detent to
  move one tile, wrapping at either end. The tiles are **Equalizer**, **Lighting**
  and **About**, in that order. The menu counts down from **five
  seconds** after the last encoder activity. When it closes in Tuning, station
  browsing resumes with a fresh countdown.
- Open **Equalizer**, then turn to select Bass, Mid or Treble. Press to edit,
  turn to adjust in 1 dB steps from −12 to +12 dB, and press again to return to
  band selection. **Reset to flat** applies 0 dB to all three bands. Hold to
  return to the menu or leave the editor idle for 15 seconds to close it.
  EQ adjustments take effect during playback. All three bands are saved together
  in ESP32 flash, including a reset to flat, and restored before playback starts.
  EQ settings carry across stations.
  Missing or invalid saved settings fall back to 0 dB on all three bands.
- Open **Lighting** and turn to adjust the LCD backlight from 5% to 100% in
  five-point steps. Changes apply immediately and save to ESP32 flash after a
  short pause or when you leave the slider. Press or hold to return to the menu.
- Open **About** to see the GitHub repository and the player's Wi-Fi name, IP
  address and MAC address. The Wi-Fi name and IP follow the current connection.
  Press or hold to return to the menu.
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
  continues and the additional menu remains accessible. Volume and tuning controls
  resume when authoritative player state returns.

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
acceleration entirely. `encoderQueueDropped` records any input-queue overflow.
The detent phase remains fixed at `11`.

## Display rendering

Listening and Tuning share a 128×128 cover, station name, title, artist and
three-line description. Tuning shows the candidate while the current station
continues playing. A ten-second countdown cancels unconfirmed tuning.

The title uses one or two lines, moving the artist and stale badge accordingly.
Descriptions use muted teal; footer verbs use amber. The header includes a cached
four-bar Wi-Fi indicator: below −80 dBm, −80 to −71, −70 to −61, or at least −60 dBm.
Disconnected Wi-Fi or loss of the player link displays a slash through the bars.

Text is composed in reusable offscreen bands, then transferred through FSMC.
Unchanged fields reuse cached content, and volume/countdown updates patch only
changed regions. The additional menu redraws the two affected tiles when focus
moves and restores the underlying screen when dismissed. No full-screen framebuffer
is allocated. See [display driver](display-performance.md)
and [fonts](ui-fonts.md).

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
bounded timeouts; a station change during setup can take
several seconds to reach the audio task. The UI shows Connecting while waiting.
All 51 station IDs and names come from SomaFM's official `channels.json` snapshot.
The standard station `.pls` files supply four explicit 128 kbps MP3 relay URLs
per station, generated into `include/StationStreams.generated.h`. This avoids
assuming every station uses an identical hostname/path. HTTP audio transport includes DNS fallback.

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

The ESP32 applies EQ after MP3 decoding with a 120 Hz low shelf, a 1 kHz
peaking filter and a 3.5 kHz high shelf. Flat uses the original PCM path.
A new setting warms for 25 ms and crossfades for 30 ms, plus the time already
queued in I²S. Filter state advances once per accepted stereo frame. The volume
ceiling varies with the selected EQ to leave room for sample peaks. At high
volume, aggressive settings can lower the overall level.

HTTPS verifies SomaFM using the bundled **USERTrust RSA root** in
`include/SomaFmCa.h`. SNTP supplies certificate-validation time automatically
through pool.ntp.org / time.google.com; no configuration screen is involved. If
SNTP or HTTPS fails, audio continues and metadata remains loading/unavailable.
There is no insecure-TLS fallback. The metadata body is capped at 16 KB and JSON
memory at 8 KB. UTF-8 title/artist strings are truncated on valid codepoint
boundaries to 80/56 bytes. The font renderer displays ASCII; unsupported Unicode
codepoints render as `?`.

## Station art

All 51 official station covers in `assets/stations` are packed as 128×128 RGB565
images in `artwork.bin`: a 4 KiB header/checksum table plus 51 images, totaling
1,675,264 bytes. The header binds the station order through a SHA256 digest.
Runtime reads validate each cover's CRC32 and cache one image in 32 KiB RAM;
missing or corrupt artwork uses a SOMA placeholder.

To refresh and install the pack with ST-Link:

```sh
python3 scripts/download_stations.py
python3 scripts/generate_station_art.py
pio run -e btt_art_installer -e btt_player -e s3_player
python3 scripts/install_station_art.py --run
# Upload the rebuilt player applications if the catalog changed.
```

Pillow is required only for generation. The installer checks the STM32 and SPI
JEDEC ID, backs up the full MCU image and affected external-flash region to `/tmp`,
then runs temporary installer firmware. It erases only the artwork region, writes
the header last, and verifies every byte and the pack SHA256. It restores the
exact original MCU image, including its bootloader, on success or failure. Build
and upload updated player firmware separately; the installer restores what was
running before installation.

Keep the boards powered until restoration completes. If interrupted while the
temporary installer is running, restore the printed MCU backup through ST-Link
at `0x08000000`, or reinstall with `btt_bootstrap`, then rerun artwork installation.
The SPI backup and result report are also retained in `/tmp`.

The 8 MiB BoyaMicro SPI NOR chip has JEDEC ID `0x684017`; SPI3 uses PB5 MOSI,
PB4 MISO, PB3 SCK and PB6 CS. Artwork occupies about 20% of the chip; installation
preserves the remaining external flash, including the firmware staging region.

## UART contract

Newline-delimited JSON, **115200 baud, 8N1**, version `v:1`, one writer per MCU.
Maximum frame buffer is 1,024 bytes including framing space; malformed/NUL/oversized
input is discarded through the next newline. Titles/artists are bounded so even worst-case JSON escaping fits. BTT UART
RX is buffered to 4 KB for display redraws. Input is not forwarded to the USB log.

Requests carry nonzero unsigned `id` values:

```json
{"v":1,"type":"get_state","id":1}
{"v":1,"type":"volume","id":2,"value":42}
{"v":1,"type":"preview","id":3,"station":"dronezone"}
{"v":1,"type":"select","id":4,"station":"dronezone"}
{"v":1,"type":"cancel_preview","id":5}
{"v":1,"type":"set_eq","id":6,"eq":[3,0,-2]}
{"v":1,"type":"set_brightness","id":7,"value":65}
```

Volume, station selection, EQ and backlight brightness receive `ack` or `error`
with the same ID and set absolute state. EQ carries exactly three integers in
bass, mid and treble order from −12 to +12. The UI coalesces volume and EQ changes
and sends the latest value at most once per 50 ms. It sends brightness after
300 ms without adjustment or when leaving the slider. Unacknowledged commands
get up to three transmissions, one second apart, before the UI requests state.
`preview` replies with `track` and its request ID; `get_state` replies with state
and active track. `cancel_preview` acknowledges cancellation. Legacy versioned
ping/pong remains available for diagnostics.

State is broadcast every second and on accepted state-changing commands:

```json
{"v":1,"type":"state","revision":8,"station":"groovesalad","volume":42,"status":"playing","wifi":true,"rssi":-77,"eq":[3,0,-2],"brightness":65,"ssid":"Studio Wi-Fi","ip":"192.0.2.42","mac":"02:53:4F:4D:41:01"}
{"v":1,"type":"track","id":0,"station":"groovesalad","metadata":"fresh","age":1200,"title":"Example title","artist":"Example artist"}
{"v":1,"type":"track","id":3,"station":"dronezone","metadata":"loading","age":0,"title":"","artist":""}
```

`track.id=0` means active-station metadata; a nonzero ID belongs to a preview.
The optional `state.rssi` is signal strength in dBm, or `null` when disconnected.
It refreshes independently of state revision. Older display firmware ignores it;
new display firmware accepts packets without it and shows unknown signal.
The optional `eq` field carries the accepted settings and signals EQ support.
The optional `brightness` field carries the saved display brightness and
signals brightness support. `ssid` and `ip` are present when available on the
current Wi-Fi connection. `mac` is the ESP32 station interface address.
Metadata states: loading, fresh, stale, unavailable. Playback states: starting,
wifi, wifi_setup, connecting, buffering, playing, retry, credentials, error. An ACK confirms
command acceptance; `playing` means the prebuffer and muted decoder warmup have
completed and software mute is released. It does not confirm physical audibility.
The UI considers six seconds without a valid state to be link loss. UI restart
cancels any abandoned preview and requests authoritative state. The ESP32 restores
the saved station, EQ and display brightness on boot and starts at the compiled
startup volume. The ESP32 saves EQ and brightness changes before acknowledging
them. Wi-Fi settings are managed through the USB console.

## Verification

Build all operational targets and run the host regressions:

```sh
pio run -e s3_player -e btt_player -e btt_bootloader -e btt_bootstrap -e btt_art_installer
python3 scripts/test_host.py
```

Host checks cover protocol framing, controls, metadata, buffering, ICY timing,
EQ and EQ clipping headroom, fonts/text caching, artwork validation, encoder/volume behavior, LEDs, Wi-Fi input,
and firmware updates. The uploader test runs against the portable C++ update
engine and exercises a lost acknowledgement and sealed-image rejection.

Optional hardware checks require the assembled player and exclusive access to
its USB port. The Wi-Fi console test briefly tries a nonexistent network and
resets the ESP32; close other serial monitors first.

```sh
python3 scripts/test_usb_wifi_console.py --port /dev/cu.YOUR_S3_PORT --run
python3 scripts/test_usb_terminal.py --port /dev/cu.YOUR_S3_PORT
# Read-only ST-Link inspection; installed firmware must match the local ELF.
python3 scripts/check_knob_led_runtime.py
# Live stream decoding; requires ffmpeg.
python3 scripts/verify_station_streams.py
```

Reports are written to `/tmp`. Audible output, display appearance, encoder feel,
and physical power-loss recovery require hardware checks.

For ESP32 EQ profiling, compile `s3_player` with `-DSOMAPLAYER_PROFILE_EQ`.
The USB console reports steady and transition cycles per stereo frame, maximum
interval between audio service calls, the minimum free internal heap, largest
internal block and minimum audio-task stack margin. At 48 kHz on a 240 MHz core,
the EQ targets are 250 cycles per frame steady and 500 during edits. Compare
`DMA-starvations` with the flat baseline and check that `EQ-clips` stays at zero.
