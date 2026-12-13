# Display fonts

The display uses bundled Roboto with native-size 4-bit alpha glyphs. Sizes are
8, 20, 22, 24 and 32 pixels; there is no runtime font download. The source and
OFL license are in `assets/fonts`, and `manifest.json` records the source hash
and generated glyph sizes.

To regenerate after changing the font specifications (Pillow required):

```sh
python3 scripts/generate_ui_fonts.py
pio run -e btt_player
```

Generated glyphs live in `src/player_ui/Fonts.generated.h`. Typography selects
fonts by field and available height. Pixel-width wrapping and ellipsis fit the
actual glyphs; unsupported Unicode renders as `?`. Opaque offscreen composition
clears shorter or empty replacement text without leaving old pixels behind.

Host regressions for glyph bounds, wrapping, blending and caches run with
`python3 scripts/test_host.py`.

## Appearance references

- [Listening](design/fonts/listening.png)
- [Listening with a short title](design/fonts/listening-short-title.png)
- [Tuning](design/fonts/tuning.png)
- [Tuning with a short title](design/fonts/tuning-short-title.png)
- [Volume popup](design/fonts/popup.png)

These are software-rendered references; assembled hardware remains the check
for appearance and readability.
