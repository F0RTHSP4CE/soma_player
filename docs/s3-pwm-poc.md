# ESP32 S3 PWM playback proof of concept

This is the earlier PWM firmware target for the photographed ESP32-S3 N16R8 board. It connects to a hardcoded Wi-Fi network, decodes Groove Salad's fixed 128 kbps MP3 stream, mixes to mono, and outputs PWM audio on **GPIO4**. It does not require the PCM5102A, BTT display, SD card, encoders, or any serial UI protocol.

## Build and flash

Keep your Wi-Fi settings in the local ignored `include/wifi_credentials.h`. A template is provided in `include/wifi_credentials.example.h`. Credentials are compiled into the firmware and are not printed to Serial. Existing local values are preserved by this port.

```sh
pio run -e s3_pwm_poc
pio run -e s3_pwm_poc -t upload --upload-port /dev/cu.YOUR_BOARD_PORT
pio device monitor -b 115200 --port /dev/cu.YOUR_BOARD_PORT
```

The default target is now the [integrated `s3_player`](integrated-player.md); select `-e s3_pwm_poc` explicitly for PWM. On the development machine, use `/Users/andrey/.platformio/penv/bin/pio` if it is not on PATH. Use `pio device list` to find the port. Close the monitor before uploading. If automatic entry into download mode fails, hold BOOT, press/release RESET, start the upload, and release BOOT when the uploader connects.

Use the board's USB-to-UART programming connector (often marked COM/UART) for both uploading and monitoring. This build sends debug output through UART0 (`ARDUINO_USB_CDC_ON_BOOT=0`); it does not enable native USB CDC logging on the other connector. Do not use the BTT display to monitor this log.

The build uses the generic `esp32-s3-devkitc-1` definition with explicit **16 MB flash and 8 MB octal PSRAM** settings for N16R8, QIO flash, 80 MHz flash clock, and the standard 16 MB partition layout. The photo's exact clone-board manufacturer remains unidentified. Startup logs report detected chip, flash and PSRAM; verify those figures on hardware. The audio buffers used here are internal RAM, so successful PSRAM initialization is not itself a playback test.

## PWM output wiring

GPIO4 is a 3.3 V digital PWM signal, not a powered speaker output. Use an RC low-pass filter and an AC-coupled **high-impedance amplifier or powered-speaker input**. Do not connect a passive speaker or low-impedance headphones directly to the GPIO.

A simple mono test filter:

```text
GPIO4 -- 1 kΩ -- A -- 1 kΩ -- B -- 1 µF -- amplifier audio input
                |            |
              10 nF        10 nF
                |            |
               GND          GND

ESP32 GND -------------------------------- amplifier signal GND
```

Use a non-polarized coupling capacitor if available. If using an electrolytic, its orientation depends on the DC voltages on both sides; the GPIO/filter side sits around 1.65 V during silence. Feed one input channel, or use separate isolation resistors if feeding both inputs of a stereo amplifier. Start with the amplifier volume low. The previous display board's bridged SPEAKER connector is not involved.

Change `SOMAPLAYER_PWM_PIN` in [platformio.ini](../platformio.ini) if needed, after checking the actual board. Avoid flash/PSRAM, USB, boot, and other occupied pins. GPIO4 is selected as the proposed free output on the pictured S3 board; there is no GPIO4 amplifier-enable function on this board.

## How it works

[main.cpp](../src/main.cpp) retains Wi-Fi setup, the 16 KB network buffer, one fixed station, and five-second retry behavior. After failures it rotates between Groove Salad's ice2, ice4, ice6, and ice5 relay endpoints; it does not change stations. Initial software gain is 0.125. No stock LCD-board control pins are configured.

[HttpAudioSource](../src/HttpAudioSource.cpp) replaces the library's generic HTTP source for this target. It logs DNS server/gateway and resolved host address, the real HTTP status or transport error string, elapsed request time on failure, redirects, and response content type. It requests HTTP/1.0 without metadata, follows up to three HTTP redirects, uses an eight-second connect timeout and ten-second read timeout, and rejects non-audio or unsupported framed responses. This source supports plain HTTP only; HTTPS requires a TLS-capable source. Retries are owned by the application.

If the board reports a stream-open error, capture the `[DNS]` and `[HTTP]` lines. A failed DNS lookup, a negative HTTPClient transport result, a non-200 response, and HTML from a captive portal are distinct failures. The original `Can't open HTTP request` message did not distinguish them. On 22 November 2026 the user's board booted successfully, detected flash/PSRAM and joined Wi-Fi. Subsequent detailed logs showed unsuccessful lookups for three SomaFM relays using the router's DNS at 192.168.100.1; no HTTP connection was attempted. That identifies the failing stage, but does not distinguish a router DNS problem from filtering or missing upstream access. Real GET requests to ice2 and ice4 succeeded from the development machine with HTTP 200 and MP3 bytes, including with the original ESP32 client user-agent; that does not prove reachability from the board's network.

After a failed lookup, the source now changes the station interface's DNS servers to **1.1.1.1 and 8.8.8.8** and retries the hostname. It uses `esp_netif_set_dns_info` rather than `WiFi.config`, preserving DHCP and the existing local IP, gateway, and subnet. It logs the active resolver addresses. Reconnection or DHCP renewal may replace those settings; a later lookup failure reapplies the fallback. If public DNS also fails, test another network such as a phone hotspot or check the router's DNS policy and internet connectivity. The firmware does not change router settings or pin relay IP addresses.

[PwmAudioOutput](../src/PwmAudioOutput.cpp) adapts the decoder's signed 16-bit PCM to Espressif's vendored PWM driver. It mixes stereo to mono and submits aligned chunks of 128 samples without blocking the decoder when the output FIFO is full. A hardware timer consumes the FIFO at the decoded sample rate, and LEDC outputs 8-bit PWM. The nominal carrier is approximately 312 kHz; the timer's integer divider makes the audio sample rate approximate. This is a decoding/audio-path test rather than a high-fidelity output.

The PWM driver remains allocated across reconnects. Stopping playback clears pending samples and holds approximately 50 percent duty (DC midpoint) until restarted. The external capacitor blocks that DC; this simple POC does not include an amplifier mute circuit or pop suppression.

See [Espressif's PWM audio documentation](https://docs.espressif.com/projects/esp-iot-solution/en/release-v2.0/audio/pwm_audio.html). The driver is vendored with its Apache-2.0 license and pinned upstream revision in [lib/EspressifPwmAudio](../lib/EspressifPwmAudio/README.md). PlatformIO, Arduino-ESP32, and ESP8266Audio versions remain pinned in the build configuration.

## Confirm decoding

Serial logs show network connection, stream startup, and every ten seconds:

- `rate`: the decoded sample rate, usually 44100 or 48000 Hz.
- `decoded`: cumulative accepted PCM sample count for the session.
- `PWM submitted`: cumulative PCM sample count handed to the PWM driver.
- `peak`: largest absolute decoded mono sample value seen in the session, before gain, up to 32768.
- Free heap, network-buffer fill, and Wi-Fi RSSI.

Increasing sample counters with a nonzero peak indicate non-silent decoded PCM reaching the output adapter. They do not prove the output waveform or attached amplifier is correct. Listen through the filter/amplifier to confirm the complete path. Counters reset when a new playback session begins. Wi-Fi or stream failure restarts the session; unsupported audio parameters or output errors are also reported and cause a retry.

## Validation

On 22 November 2026 the user confirmed audible audio output on the ESP32-S3 PWM prototype after amplifier hookup. This validates the basic end-to-end path: Wi-Fi streaming, MP3 decoding, and PWM output through the connected audio hardware. It does not establish audio quality, prolonged stability, or recovery behavior. Initial decoder startup errors and a buffer underflow were reported before playback became audible; those observations remain relevant if interruptions recur.

On 22 November 2026 the S3 target compiled successfully with the pinned toolchain. Runtime network, decoder, and PWM allocations are additional to reported static RAM. Both generated bootloader and application headers identify ESP32-S3. The HTTP diagnostics revision is also build-checked.

The host test exercises the actual adapter source against a fake PWM driver: no lost/duplicated samples across backpressure and partial writes, mono mixing including the signed minimum, timer rate changes, restart without reallocation, and error propagation. Run it with:

```sh
c++ -std=c++17 -Wall -Wextra -Werror -Itests/pwm/support -Iinclude \
  tests/pwm/test_output.cpp src/PwmAudioOutput.cpp -o /tmp/somaplayer-pwm-test
/tmp/somaplayer-pwm-test
```

Remaining hardware checks: confirm Wi-Fi/stream recovery, monitor heap over a prolonged session, and assess interruptions/noise. Oscilloscope measurements of the output have not been reported. Firmware flashing and listening were performed by the user.

The earlier original-ESP32 DAC experiment remains available as `pio run -e analog_poc` using [src/legacy/analog_poc.cpp](../src/legacy/analog_poc.cpp). Its wiring is incompatible with the S3 target.
