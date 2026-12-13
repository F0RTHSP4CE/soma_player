# Initial feasibility investigation

Recorded 22 November 2026. Hardware has not yet arrived.

Hardware superseded: the user has since selected separate ESP32-S3 and BIGTREETECH TFT35-E3 V3.0 boards connected over UART. See the [current hardware architecture](hardware-architecture.md); the board specifications and pin assumptions below apply only to the initial AITRIP candidate.

Design update: the player will most likely have no integrated speaker. The current enclosure concept assumes external audio. The onboard-speaker route below remains an initial feasibility option; the actual output hardware, connector, and volume-control path must be selected and validated. See the [current enclosure plan](design/enclosure/README.md).

## Conclusion

A standalone SomaFM player appears feasible on this class of ESP32 board. The proposed first version streams 128 kbps MP3 over Wi-Fi, decodes it locally, and plays through the onboard mono amplifier while providing touchscreen station selection and volume controls. Continuous playback with the UI active remains a hardware validation task.

## Target hardware

User-provided listing title: “AITRIP 4.0'' ESP32 Touchscreen, Esp32 Display 4.0'' 320x480 Touch LCD Screen ST7796 Driver LCD TFT Screen Module Type-C Compatible with Arduino”.

[Amazon listing](https://www.amazon.com/dp/B0GGB5W5XK?th=1), product ID B0GGB5W5XK. Amazon could not be accessed during the investigation.

The closest documented match is the [LCDWIKI E32R40T](https://www.lcdwiki.com/4.0inch_ESP32-32E_Display). This is a working hypothesis, not a confirmed identity. Do not copy its pin assignments until the PCB marking, module marking, and revision are checked.

The matching vendor documentation specifies:

| Component | Documented specification |
| --- | --- |
| Processor | ESP32-D0WD-V3, dual core, up to 240 MHz |
| Memory | 520 KB SRAM and 4 MB flash; no PSRAM listed |
| Wireless | 2.4 GHz 802.11b/g/n Wi-Fi; Bluetooth 4.2 |
| Display | ST7796S, 320×480, SPI |
| Touch | XPT2046 resistive touch, SPI |
| Audio | ESP32 DAC feeding an FM8002E mono amplifier and speaker connector |
| Speaker capability | Up to 1.5 W into 8 Ω or 2 W into 4 Ω at 5 V |
| Other | USB-C programming/power, microSD, lithium battery connector and charging circuit |

Sources: [vendor product page](https://www.lcdwiki.com/4.0inch_ESP32-32E_Display), [hardware manual](https://www.lcdwiki.com/res/E32R40T/4.0inch_ESP32-32E_E32R40T_E32N40T_User_Manual.pdf).

## SomaFM integration

[SomaFM's listening page](https://somafm.com/listen/) publishes MP3 and AAC playlist links, including 128 kbps MP3 and both SSL and non-SSL options. The player can resolve published playlists to audio streams without rendering the website. Prefer HTTPS where the selected software and available memory permit it; validate redirects and certificates.

[SomaFM's API notice](https://somafm.com/linktous/api.html) states that the API is no longer available to third parties. Do not base the product on undocumented JSON/XML endpoints. Start with a maintained station preset list using published listening links. Artist/title display is conditional on usable ICY stream metadata and decoder support; the UI needs a fallback. The API notice does not itself establish restrictions on ordinary playback through the public listening links.

Live playback has stop/play semantics: resuming reconnects to the live broadcast. There is no promised seek, track skip, or time-shift feature.

## Proposed software approach

Use C++ with Arduino tooling initially, with the exact ESP32 core and library versions pinned after a compatibility check. Evaluate [ESP8266Audio](https://github.com/earlephilhower/ESP8266Audio): despite its name, it supports ESP32, MP3 decoding, network audio sources, and the ESP32 internal DAC. The internal DAC is a plausible path to the matching board's onboard amplifier, subject to confirming pins and software compatibility.

The current [ESP32-audioI2S](https://github.com/schreibfaul1/ESP32-audioI2S) documentation requires PSRAM and describes limited applicability of the original ESP32. Do not adopt its current version by default on the assumed board. [ESP-ADF](https://github.com/espressif/esp-adf) is another possible audio stack, but its version and board integration require evaluation.

Use the vendor display/touch examples to establish the hardware configuration before choosing the final graphics library. A full 480×320 RGB565 framebuffer takes 307,200 bytes (300 KiB), a large fraction of the listed SRAM before networking and decoding. Use partial drawing buffers, restrained screen updates, small fonts/assets, and a bounded audio buffer. Treat simultaneous HTTPS, decoding, and display activity as a measurement task.

## Proposed first version

- Wi-Fi setup, saved credentials, and reconnection.
- Station list, local favorites, and last selected station.
- Play/stop, volume, and mute.
- Station name, playback status, and artist/title when supplied.
- Actual station covers downloaded ahead of time and bundled locally, with no image fetching during playback. See the [cover design and asset plan](design/README.md#station-covers).
- Brightness, connection settings, and clear recovery actions.

The onboard output is mono and uses the ESP32 DAC, so it is best treated as a basic listening/prototype path. Higher-quality stereo or line output would require an external DAC and a verified GPIO plan. A separate speaker and USB power supply/cable are required unless supplied with the board. An SD card, battery, phone, and intermediary server are not part of the proposed basic playback architecture.

## Validation when the board arrives

1. Photograph PCB/module markings; confirm model, revision, flash, PSRAM, connectors, and schematic.
2. Run vendor display and touch examples; calibrate touch and verify landscape rotation.
3. Verify amplifier enable control and DAC-to-speaker signal path with a short local audio sample.
4. Stream one SomaFM 128 kbps MP3 station; measure free heap and buffering behavior.
5. Add the UI and test uninterrupted playback, station changes, metadata, Wi-Fi loss, and server failures.
6. Verify startup, saved preferences, volume/mute behavior, power stability, and a prolonged listening session.

## Open questions

Exact AITRIP PCB identity; speaker inclusion and connector polarity; DAC and amplifier pins; exposed pins for optional stereo; practical HTTPS memory use; metadata availability per station; sustained audio/UI performance; and the desired enclosure/orientation. Bluetooth audio is outside the initial scope.
