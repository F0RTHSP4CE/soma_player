# Two board player architecture

Current hardware direction, updated 23 November 2026. This supersedes the earlier single-board AITRIP ESP32-32E design. The user supplied photographs of both new boards and specified that networking/playback run on the ESP32 while the other board provides the UI over a serial link.

## Boards and responsibilities

| Component | Identification | Responsibility |
| --- | --- | --- |
| Audio and network controller | Photo marking: ESP32-S3 N16R8; exact development-board manufacturer/revision unconfirmed | Wi-Fi, station presets and stream URLs, buffering, decoding, playback volume/mute, authoritative playback state |
| UI controller | BIGTREETECH TFT35-E3 V3.0; user confirms STM32F207VCT6, rear photo supplied | Display, preloaded station covers, one push encoder, serial requests, presentation of playback/network state; touchscreen unused |
| Audio output | Proposed PCM5102A module | Convert three-wire I²S from the S3 to stereo analog line output |

The ESP32-S3 module family uses dual-core Xtensa LX7 processors up to 240 MHz. N16R8 specifies 16 MB flash and 8 MB octal PSRAM. See the [Espressif module datasheet](https://documentation.espressif.com/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf). Read back chip/flash/PSRAM details during bring-up; the development board's exact identity is not established from the module marking alone.

The ESP32-S3 has no built-in analog DAC. The old GPIO26 internal-DAC firmware cannot be used on it; see the supported SoCs in [Espressif's DAC documentation](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/dac.html). An external PCM5102A is the proposed output path. It supports three-wire I²S without an external MCLK using its internal PLL, subject to the module's strapping and power configuration. [TI datasheet](https://www.ti.com/lit/ds/symlink/pcm5102a.pdf)

The [BTT hardware repository](https://github.com/bigtreetech/BTT-TFT35-E3-V3.0) contains the display board's guide and hardware files. Its [stock firmware](https://github.com/bigtreetech/BIGTREETECH-TouchScreenFirmware) supports serial communication for printer operation. Our radio UI requires custom firmware or a deliberate adaptation of those sources; the board is not assumed to provide generic drawing commands over its stock printer protocol. The user confirms **STM32F207VCT6**, so use the STM32 TFT35 E3 variant. The STM32F207VC has 256 KB flash and 128 KB system SRAM, with a Cortex-M3 CPU up to 120 MHz; use the exact part's memory limits for the linker. [ST product documentation](https://www.st.com/en/microcontrollers-microprocessors/stm32f207vc.html)

The user explicitly does not require preservation of the existing BTT firmware and has an ST-Link programmer. A backup is not a prerequisite. The initial UI target uses direct SWD programming, starts at 0x08000000, and may replace the existing firmware/bootloader. It uses the generic STM32F207VC variant's internal-HSI PLL configuration at 120 MHz rather than assuming a board crystal frequency.

The 25 November bootloader implementation supersedes that initial application
layout: `btt_player` now starts at `0x08010000`, with the first 64 KiB reserved
for `btt_bootloader`. A one-time combined `btt_bootstrap` installation is required
before display updates can use the existing USART2 link through the ESP32 USB
port. See [installation, recovery and validation](display-updates.md).

The [E3 variant definition](https://raw.githubusercontent.com/bigtreetech/BIGTREETECH-TouchScreenFirmware/master/TFT/src/User/Variants/pin_TFT35_E3_V3_0.h) includes the [TFT35 V3 definition](https://raw.githubusercontent.com/bigtreetech/BIGTREETECH-TouchScreenFirmware/master/TFT/src/User/Variants/pin_TFT35_V3_0.h). These confirm a 480×320 landscape UI and existing encoder signals PA8 (A), PC9 (B), and PC8 (button). The current UI uses this logical resolution with encoder-only navigation; touchscreen input is not used.

## Data flow

```mermaid
flowchart LR
    Network["Wi-Fi / SomaFM"] --> Audio["ESP32-S3\nStreaming and playback"]
    UI["BTT TFT35-E3\nDisplay and one push encoder"] <-->|"UART: commands and state"| Audio
    Covers["Preloaded station covers"] --> UI
    Audio -->|"BCLK / WS / DATA"| DAC["PCM5102A"]
    DAC -->|"Stereo line output"| External["Powered speakers or amplifier"]
```

Audio stays on the S3/DAC path. The serial connection carries commands, status, station IDs, and separate title/artist metadata for the playing and highlighted candidate stations. Tuning previews must not interrupt current audio; metadata responses are keyed by station ID and preview request ID, with loading/error/freshness state. The selected metadata source is `https://somafm.com/songs/<station-id>.json`: `songs[0].title` and `songs[0].artist` describe the current track, as confirmed by the user. Fetch it independently of audio for both playing and highlighted stations; see the [UI metadata contract](design/README.md#track-title-and-artist). Covers are preloaded on UI-side storage and selected by station ID; they are not sent repeatedly over UART. The four covers are now embedded as 128×128 RGB565 in STM32 flash (131,072 bytes total), looked up by stable station ID without a framebuffer.

## Serial connection

Use a dedicated hardware UART on the S3, separate from debug/programming: 115200 baud, 8 data bits, no parity, one stop bit, full duplex. Current display firmware uses **USART2 on the five-pin RS232 connector** so the serial cable also carries power. Viewed from behind with EXP connectors at the top, pins run left to right: **RST, RX2/PA3, TX2/PA2, GND, +5V**. Leave RST disconnected. Connect TX2 to S3 GPIO13 RX, RX2 to S3 GPIO14 TX, and common GND; supply regulated 5 V through the power pin using one source. See [wiring and power details](btt-ui-poc.md). The [manufacturer pinout](https://github.com/bigtreetech/BTT-TFT35-E3-V3.0/blob/master/Hardware/BTT%20TFT35-E3%20V3.0PIN.jpg) identifies the signals. Earlier UART4 operation on PC10 TX / PC11 RX was user-confirmed; the move to USART2 still needs hardware confirmation.

| Connection | Destination |
| --- | --- |
| S3 UART TX | BTT UART RX |
| S3 UART RX | BTT UART TX |
| S3 GND | BTT GND |

Use 3.3 V TTL logic after verifying the selected BTT connector's circuitry. Do not infer signal voltage from a connector's power pin or its RS232 label. Check whether the chosen interface exposes MCU TTL directly or includes a transceiver. Board power and signal levels are separate: do not connect a 5 V power pin to an ESP32 GPIO. Leave reset disconnected for the initial serial link. Establish the power wiring separately, accounting for any concurrent USB connections.

## Proposed protocol

Start with newline-delimited UTF-8 JSON and a 1,024-byte frame buffer including framing space. Discard oversized/malformed frames and recover at the next newline. Serialize strings with proper escaping. Each board sends a versioned hello on startup. The initial integrated implementation is documented in [the UART contract](integrated-player.md#uart-contract); later extensions remain design work.

- UI requests: select station by ID, set absolute volume (zero means mute), request current state. The UI has no separate play/stop action; playback starts automatically.
- S3 replies: acknowledgement/error with request ID, plus authoritative state containing selected station, playback status, volume/mute, Wi-Fi status, and track title/artist with explicit metadata availability. A separate preview request/response supplies the highlighted station's own title and artist without committing playback selection.
- Use absolute state-setting commands so retries do not accidentally toggle playback or apply volume twice.
- Include protocol version, request IDs, bounded metadata lengths, a state revision, and a periodic heartbeat/state refresh. Document exact JSON fields when implementing both endpoints.
- On UI restart/reconnect, request a complete state snapshot. Losing the UI link should not automatically stop audio. Show link loss on the UI and replace speculative state with the S3's confirmed state when communication resumes.
- Wi-Fi credentials are compile-time ESP32 configuration only. There is no on-device configuration flow or credential message; never include passwords in logs or routine state messages.

## Controls and enclosure

The current requirement is **one push encoder and no touchscreen interaction**.
Turn to change volume; press to enter station tuning, turn to browse, and press
again to confirm. Continue the current stream until selection is confirmed.
The BTT's existing encoder provides PA8/PC9 rotation and PC8 press. Process it on
the UI MCU and send semantic station/absolute-volume commands to the S3.

Wi-Fi credentials can be entered over ESP32 USB serial and saved in NVS; an
optional compiled fallback supports initial startup. Station presets and
station/volume startup defaults remain compiled in. There
are no settings, network configuration, favorites or touch-navigation screens.
See the complete [encoder UI design and screen inventory](design/README.md).

The enclosure remains a 3D-printed vintage radio with external audio and no
integrated speaker. Earlier two-knob renders are superseded: fit the 3.5-inch
BTT display and a single encoder, accounting for its fixed board position, mounts,
connector access, antenna clearance and wiring. Dimensioned CAD remains separate.

## Firmware status and next bring-up steps

The default `s3_player` now integrates MP3/I²S playback, UART commands on GPIO13/14,
and HTTPS title/artist metadata. `btt_player` implements the encoder-only UI and
four flash-resident official station covers. Both targets compile; combined
hardware verification remains pending. See [integrated player instructions and
protocol](integrated-player.md). The earlier `s3_i2s_poc`, `s3_pwm_poc`, tone and
UART bring-up targets remain available as isolated diagnostics.

The explicit `analog_poc` environment and `src/legacy/analog_poc.cpp` retain the original ESP32-32E internal-DAC experiment. Its compile-time guard requires the original ESP32; it must not be flashed as an S3 build.

The new `btt_ui_poc` and `s3_uart_poc` targets provide standalone display/encoder and UART ping/pong tests. They do not yet implement playback controls. See [BTT bring-up instructions](btt-ui-poc.md).

1. Flash both integrated targets and verify encoder direction, volume and station confirmation.
2. Check metadata for both the playing station and highlighted candidates without interrupting audio.
3. Exercise Wi-Fi and UI-link recovery and run a prolonged playback test.
4. Evaluate actual display typography/covers and add Unicode fonts if needed.
5. Measure the actual boards and encoder before producing printable enclosure CAD.

The user confirmed audible S3 PWM playback on 22 November 2026. BTT LCD startup, local UART loopback on both boards, and inter-board ping/pong exchange at 115200 baud are also user-confirmed. Encoder/button behavior, playback control over UART, streamed I²S music playback, prolonged playback stability, and recovery behavior remain unvalidated.

On 22 November 2026, the user confirmed sound from the DAC after the standalone I²S tone diagnostic was added. The report does not identify which firmware was running; audible DAC output is confirmed, while station playback through I²S remains to be explicitly confirmed.

On 23 November 2026, the user confirmed that a bad solder joint on a DAC configuration jumper caused the hand-sensitive noise/dropouts. Repairing that joint resolved the problem; the specific jumper was not reported.

On 23 November 2026, the connected STM32F207 display was benchmarked over ST-Link with GPIO and FSMC backends at 120 MHz. Both returned LCD ID 0x9488. The new default FSMC driver, batched character writes and partial tuning updates reduce a station-browsing redraw from about 189 ms (full GPIO) to 15 ms (partial FSMC). Normal player firmware was restored and verified afterward. See [measurement details](display-performance.md).
