# Analog playback proof of concept

Historical target: the original ESP32-32E display board. The project now uses an ESP32-S3 plus a BTT UI controller; see the [current architecture](hardware-architecture.md) and [current S3 PWM POC](s3-pwm-poc.md). This internal-DAC POC is incompatible with the S3 and is retained as an earlier experiment in `src/legacy/analog_poc.cpp`. It must be selected explicitly using `-e analog_poc`.

Minimal firmware for the unmodified 4-inch ESP32-32E board: hardcoded Wi-Fi credentials, one fixed Groove Salad 128 kbps MP3 stream, and playback through the existing analog audio circuit. There is no GUI, cover loading, encoder handling, SD card use, or external PCM5102A configuration. The LCD backlight is off and diagnostics go to Serial at 115200 baud.

## Audio path

MP3 stream → software decoder → stereo-to-mono mix → ESP32 internal DAC2 on GPIO26 → existing filter/amplifier → SPEAKER connector. GPIO4 is driven low to enable the amplifier and high during startup/reconnection. Start with the stock board and amplifier still fitted.

The SPEAKER connector is a bridged amplified output for a passive speaker, not a ground-referenced line/headphone jack. Connect the speaker across its two terminals; do not connect either speaker terminal to ground. For an external amplifier or headphones, a suitable output circuit is needed. The existing GPIO26 DAC signal and the speaker connector are different points in the audio path.

The pin map comes from the [board documentation](https://www.lcdwiki.com/4.0inch_ESP32-32E_Display). Amplifier shutdown polarity and bridged outputs are described in the [vendor-linked FM8002E datasheet](https://www.lcdwiki.com/res/PublicFile/FM8002E.pdf). Confirm the actual PCB revision when it arrives.

## Configure

Edit `include/wifi_credentials.h` and replace the two placeholder strings with your 2.4 GHz Wi-Fi SSID and password. The file already exists locally and is ignored by Git. On a fresh checkout, copy `include/wifi_credentials.example.h` to that filename. These credentials are compiled into the firmware; they are not requested at runtime or printed to Serial.

Without configured credentials, the firmware builds but keeps the amplifier disabled and prints a configuration message instead of attempting playback. An empty password is allowed for an open network. Escape double quotes and backslashes if they appear in C++ string values.

The fixed station URL and initial gain are near the top of [analog_poc.cpp](../src/legacy/analog_poc.cpp). The initial gain is 0.125 to start quietly. Change it and rebuild if needed; there are no runtime volume controls.

## Build and flash

Use PlatformIO Core or the PlatformIO VS Code extension. Run from the project root:

```sh
pio run -e analog_poc
pio run -e analog_poc -t upload
pio device monitor -b 115200
```

If multiple serial devices are attached, specify the board's port:

```sh
pio device list
pio run -e analog_poc -t upload --upload-port /dev/cu.YOUR_BOARD_PORT
pio device monitor -b 115200 --port /dev/cu.YOUR_BOARD_PORT
```

On the development machine, PlatformIO is also available at `/Users/andrey/.platformio/penv/bin/pio` if `pio` is not on PATH. The project uses a local `.pio-core` directory for its downloaded toolchain and packages. The first build needs internet access. Close the serial monitor before uploading. If automatic flashing fails, hold BOOT, press/release RESET, start upload, and release BOOT once the uploader connects.

Dependencies are pinned in [platformio.ini](../platformio.ini): Espressif32 platform 6.13.0, Arduino-ESP32 2.0.17 (PlatformIO package 3.20017.0), and ESP8266Audio 1.9.7. This deliberately uses the original ESP32 DAC support in the older audio library; do not upgrade only one dependency without checking compatibility. The small output adapter releases the legacy I2S driver between playback sessions so retries do not leave it installed.

## Expected behavior

1. The amplifier starts disabled, and the backlight stays off.
2. Serial reports Wi-Fi connection, IP address, and signal strength without exposing the password.
3. The device opens `http://ice2.somafm.com/groovesalad-128-mp3` and starts mono playback.
4. Every ten seconds it logs available heap, audio-buffer fill, and Wi-Fi signal strength.
5. If Wi-Fi or playback fails, it disables the amplifier, releases the playback session, and retries after five seconds. A Wi-Fi connection attempt times out after twenty seconds; HTTP operations also take time in the library.

The stream is intentionally plain HTTP for this first audio/network test. No ICY metadata is requested, and no SomaFM API is used. Its endpoint was checked on 22 November 2026 and returned HTTP 200 with `audio/mpeg` and a reported bitrate of 128 kbps. Published station playlist: [Groove Salad MP3](https://somafm.com/groovesalad.pls).

## Validation

Compiled successfully on 22 November 2026 using the pinned PlatformIO environment. Reported usage: 897,825 bytes of application flash and 62,292 bytes of static RAM. Runtime Wi-Fi, decoder, and DMA allocations are additional to the static RAM figure. A compiler deprecation warning originates in the Arduino framework's unused ADC/I2S code.

Build validation and network endpoint checks can be performed without the board. Actual sound, amplifier behavior, sustained streaming, and recovery must be verified on hardware. A successful build does not establish those results.

When the board is available, verify audible playback, then disconnect/reconnect the Wi-Fi network and confirm automatic recovery. Leave playback running while checking heap reports for a continuing decline and listening for interruptions. If the stream opens but no sound is heard, check the speaker connection, power supply, amplifier marking/polarity, and GPIO26 signal before changing the pin map.
