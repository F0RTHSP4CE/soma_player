# ESP32-S3 I²S playback proof of concept

The standalone `s3_i2s_poc` target plays Groove Salad's 128 kbps MP3 stream through an external PCM5102A DAC. It uses the existing Wi-Fi credentials, HTTP/DNS fallback, 16 KB network buffer, relay rotation and five-second reconnect handling from the confirmed PWM prototype. Initial software gain is 0.125. This standalone playback target does not yet implement the display UART protocol or playback controls.

## Wiring

Power off before wiring. These numbers are GPIO labels on the ESP32-S3 N16R8 header, not physical header positions.

| PCM5102A module signal | ESP32-S3 connection |
| --- | --- |
| BCK / BCLK | GPIO5 |
| LCK / LRCK / WS | GPIO6 |
| DIN | GPIO7 |
| GND | GND |
| SCK / MCLK | GND; no ESP32 connection |

Keep GPIO13/14 reserved for the display UART (RX13 / TX14); these replace the earlier confirmed GPIO16/17 assignment. GPIO4 is not used by this target.

Configure the DAC for I²S: FMT low, XSMT high (3.3 V, unmuted), DEMP low, and FLT low for normal latency, unless the module already supplies these straps. Do not override an existing hardwired strap with the opposite supply. SCK is held low for the DAC's internal BCK-derived PLL; firmware does not route MCLK to a GPIO. See the [TI PCM5102A datasheet](https://www.ti.com/lit/ds/symlink/pcm5102a.pdf).

Module power is board-specific: use 5 V on VIN only if the module supports it through an onboard regulator; a 3.3 V supply input requires 3.3 V. Never apply 5 V to DAC logic pins. Connect L/R/GND analog outputs to the amplifier's line inputs; these outputs do not directly drive a passive speaker. The PWM RC filter is not used. Start with amplifier volume low.

## Build and flash

Keep the existing ignored `include/wifi_credentials.h`; no credentials change is needed. Use the S3's COM/UART USB connector for programming and 115200-baud logs, as with the PWM prototype.

```sh
pio run -e s3_i2s_poc
pio run -e s3_i2s_poc -t upload --upload-port /dev/cu.YOUR_BOARD_PORT
pio device monitor -b 115200 --port /dev/cu.YOUR_BOARD_PORT
```

`pio run` without an environment now builds the [integrated `s3_player`](integrated-player.md); select `-e s3_i2s_poc` explicitly for this standalone POC. On the development machine, use `/Users/andrey/.platformio/penv/bin/pio` if needed. Close the monitor before uploading. The separate `s3_pwm_poc` target remains available to restore the previously confirmed mono PWM output on GPIO4.

Expected logs include:

```text
SomaPlayer ESP32-S3 stereo I2S playback POC
I2S stereo output: BCLK=GPIO5, WS=GPIO6, DATA=GPIO7, 44100 Hz, 16-bit, no MCLK
Playback started: Groove Salad -> MP3 -> stereo I2S.
```

The sample rate follows the decoded stream and can change. Every ten seconds, logs report rate, accepted stereo frames (`decoded` and `submitted` count the same accepted frames in this target), pre-gain peak, heap, network-buffer fill, and RSSI. A nonzero peak and advancing counters confirm PCM is submitted to DMA; listening confirms the DAC/amp path.

Startup also prints `[I2S GPIO]` register readbacks for BCLK, WS and DATA:
GPIO output-enable, open-drain bit, matrix signal, output-enable source and drive
level. The expected open-drain bit is **0**. These diagnostics only read state;
they do not alter pin routing or drive strength. ESP-IDF's `i2s_set_pin()` selects
output mode, and `gpio_set_direction(GPIO_MODE_OUTPUT)` explicitly clears
open-drain mode. A slow-looking edge therefore needs comparison at the ESP32
header and DAC input, with a compensated 10× probe, short ground and sufficient
scope sample rate; its shape alone does not establish open-drain operation.

## Isolate silence with a test tone

The `s3_i2s_tone` environment uses the same output driver and pins without Wi-Fi,
HTTP, credentials or MP3 decoding. It generates a 1 kHz tone on both channels at
48 kHz, repeating two seconds of tone and one second of silence. Tone amplitude
is about 9% of digital full scale; start with amplifier volume low.
Setup explicitly disables Wi-Fi and Bluetooth and logs `[radio] Wi-Fi=OFF,
Bluetooth=OFF`; if shutdown fails, the test halts. No credentials are loaded.

At 115200 baud, USB serial commands select `t` for continuous tone, `s` for
digital silence, or `a` for the default alternating pattern. Silence keeps I²S
clocks running, allowing a noise comparison without changing wiring or power.
The PCM5102A can automatically mute its analog output after sustained zero data,
so silence mode is not an independent test of the unmuted analog noise floor.

Command `q` instead sends constant +1 LSB (16-bit PCM) on both channels at unity
gain. This tiny DC offset prevents zero-data auto-mute without generating a tone.
Compare hand-sensitive noise in `q` versus `s`, leaving power, gain and wiring
unchanged. Noise in `q` but not `s` is consistent with the DAC's auto-mute hiding
noise during zero-data silence; it does not by itself locate the source. If `q`
is quiet but `t` is noisy, investigate signal-dependent interference/distortion.
The gain must remain unity for +1 LSB to survive integer attenuation.

```sh
pio run -e s3_i2s_tone -t upload --upload-port /dev/cu.YOUR_BOARD_PORT
```

Serial logs identify the tone build and report accepted frames and peak every
three seconds. Increasing frame counts prove DMA accepts PCM, not that the DAC
produces analog output. If this test is also silent, check DAC supply at the
module, common ground, XSMT high (unmuted), FMT low (I²S), SCK grounded, and the
GPIO5/6/7 connections. Verify the module's jumper labels before changing straps.
If a scope or logic analyzer is available, expect WS about 48 kHz and BCLK about
1.536 MHz (32 clocks per stereo frame); DIN should carry data during tone periods.
If the tone works, restore `s3_i2s_poc` and inspect its HTTP/decoder logs.

## Implementation and validation

[I2sAudioOutput](../src/I2sAudioOutput.cpp) uses I2S0 in master transmit mode with standard I²S framing, signed 16-bit stereo and eight 256-frame DMA buffers. Mono input is duplicated to both channels. Nonblocking DMA writes let the decoder retry when the queue is full. DMA clears to silence on underflow; driver/pin/rate/write errors are logged and trigger the existing retry path. Stopping clears DMA and uninstalls the driver so reconnects release its resources. The APB-derived I²S clock is used with APLL disabled.

The S3 retains the pinned Arduino-ESP32 2.0.17 / ESP-IDF 4.x build and its legacy I²S driver API. On 22 November 2026, both `s3_i2s_poc` and the retained `s3_pwm_poc` compiled successfully. The I²S build uses 854,561 bytes of flash and 60,920 bytes of static RAM. After the standalone tone diagnostic was added, the user confirmed audible DAC output on 22 November 2026. The report did not specify whether the tone or station playback build was running; streamed I²S music playback still needs explicit confirmation. Previously confirmed hardware milestones are audible PWM playback, BTT LCD startup, local loopback on both boards, and inter-board UART ping/pong. Flashing this standalone playback build replaces the UART responder on the S3.

The tone log also reports `DMA-starvations`, counting driver `I2S_EVENT_TX_Q_OVF`
events. Increasing counts indicate the application fell behind DMA buffer
consumption; startup may contribute some events. Counts are not silent-sample
counts, and a zero count does not exclude every partial-buffer underrun. This
check can identify a software source of gaps but does not itself explain the
user's repeatable hand-proximity trigger. On 23 November 2026, the user confirmed that repairing a bad solder joint on one of the DAC configuration jumpers resolved the hand-sensitive noise/dropouts. The specific jumper was not identified. DMA starvation was investigated as a possibility but was not established as the cause.
Both I²S targets compiled with this diagnostic on 23 November 2026.

## Resolved DAC hardware fault

On 23 November 2026, the user traced the hand-sensitive distortion and interrupted
tone to a bad solder joint on one of the DAC solder jumpers. Repairing it resolved
the problem. The user did not identify which jumper. This confirms the hardware
cause of this incident; no I²S pin-mode fault was found. Startup register readbacks
showed GPIO5/6/7 with output-enable=1 and open-drain=0. For future bring-up, verify
electrical continuity of each configuration strap rather than relying on its
visual appearance. Normal intended settings are H1/FLT low, H2/DEMP low,
H3/XSMT high, and H4/FMT low for the common GY-style module.
