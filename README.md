# SomaPlayer

A standalone SomaFM internet radio player using an ESP32-S3 for networking/playback and a BIGTREETECH TFT35-E3 V3.0 for the UI, connected over UART. A PCM5102A provides external stereo audio output.

Controls use one push encoder: turn for volume, press to browse stations, then press to confirm. The touchscreen is unused. Configure Wi-Fi over the ESP32 USB serial port at 115200 baud by typing `wifi`; successful credentials are saved on the ESP32.

The default firmware is now the integrated `s3_player`, paired with `btt_player`
on the display. It includes I²S playback, encoder controls, all 51 SomaFM stations, locally stored
station covers, and title/artist metadata for both the playing and highlighted
stations. Covers are installed in the display’s onboard 8 MiB SPI flash. Both
builds pass; artwork installation was verified by complete readback, and all 51
streams passed a host MP3 decode check. Prior DAC playback and UART diagnostics
were user-confirmed.

- [Update both boards through ESP32 USB; initial bootloader installation](docs/display-updates.md)
- [Display performance: FSMC driver and measured results](docs/display-performance.md)
- [Antialiased display fonts, previews and classic-font rollback](docs/ui-fonts.md)
- [Flash and use the integrated player](docs/integrated-player.md)
- [Set up Wi-Fi through USB serial](docs/integrated-player.md#usb-wi-fi-setup)
- [Current hardware architecture and serial link](docs/hardware-architecture.md)
- [Bring up the BTT screen and UART link with ST-Link](docs/btt-ui-poc.md)
- [Build and wire the ESP32-S3 I²S DAC playback POC](docs/s3-i2s-poc.md)
- [Build and wire the ESP32-S3 PWM playback POC](docs/s3-pwm-poc.md)
- [Earlier ESP32-32E analog playback POC](docs/analog-poc.md) — incompatible with ESP32-S3
- [Initial feasibility investigation](docs/initial-investigation.md)
- [Encoder-only UI designs and screen inventory](docs/design/README.md)
- [Printable vintage radio enclosure concept](docs/design/enclosure/README.md)

