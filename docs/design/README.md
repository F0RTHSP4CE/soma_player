# Current interface references

The player uses one push encoder: turn for volume, press to browse stations,
turn to choose, and press to confirm. Ten seconds idle cancels tuning. Wi-Fi is
configured over USB and saved on the ESP32. The touchscreen is unused.

Listening and Tuning share a station cover, title, artist and description.
Tuning previews a candidate while current audio continues. A centered popup
shows temporary volume adjustments. The palette uses a warm dark background,
ivory text, amber accents and muted teal descriptions.

Hold the encoder button for 650 ms to open the additional menu. Its Display,
Lighting and About tiles are samples. Turn to move the highlight one tile at a
time. The menu shows the time remaining before it dismisses itself after five
seconds of inactivity. Pressing a sample tile restarts that countdown.

After building `btt_player`, run `python3 scripts/demo_additional_menu.py` with
Pillow installed to capture 480 × 320 host screenshots in
`artifacts/additional-menu/`. The demo runs the display firmware with simulated
encoder input and writes its RGB565 output to a host framebuffer.

- [Implemented behavior](../integrated-player.md#encoder-behavior)
- [Current font and screen references](../ui-fonts.md#appearance-references)
