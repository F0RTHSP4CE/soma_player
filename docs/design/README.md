# Current interface references

The player uses one push encoder: turn for volume, press to browse stations,
turn to choose, and press to confirm. Ten seconds idle cancels tuning. Wi-Fi is
configured over USB and saved on the ESP32. Touch input and settings menus are
unused.

Listening and Tuning share a station cover, title, artist and description.
Tuning previews a candidate while current audio continues. A centered popup
shows temporary volume adjustments. The palette uses a warm dark background,
ivory text, amber accents and muted teal descriptions.

- [Implemented behavior](../integrated-player.md#encoder-behavior)
- [Current font and screen references](../ui-fonts.md#appearance-references)
