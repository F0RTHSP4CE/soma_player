# SomaPlayer

A standalone SomaFM internet radio player using an ESP32-S3 for networking/playback and a BIGTREETECH TFT35-E3 V3.0 for the UI, connected over UART. A PCM5102A provides external stereo audio output.

Turn the push encoder for volume, tap to browse stations, then tap to confirm. Hold the encoder button to open the additional menu. The touchscreen is unused. Configure Wi-Fi over the ESP32 USB serial port at 115200 baud by typing `wifi`. Successful credentials are saved on the ESP32.

The default firmware is `s3_player`, paired with `btt_player` on the display.
It supports all 51 SomaFM stations, locally stored covers, and title/artist metadata
for the playing and highlighted stations.

- [Web panel for station, volume, and equalizer](docs/web-panel.md)
- [Build, flash and use the player](docs/integrated-player.md)
- [Hardware wiring](docs/hardware-architecture.md)
- [Display installation, updates and recovery](docs/display-updates.md)
- [Display driver](docs/display-performance.md)
- [Fonts and screen references](docs/ui-fonts.md)

Operational targets are `s3_player`, `btt_player`, `btt_bootloader`, `btt_bootstrap`
and `btt_art_installer`. After building, run `python3 scripts/test_host.py` for
host regressions. Asset generation additionally requires Pillow; upload and live
USB checks require pyserial. PlatformIO's Python environment provides upload dependencies.
