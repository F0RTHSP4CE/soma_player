# Display fonts

The default `btt_player` uses regular-width Roboto in regular weight throughout,
rasterized at native sizes with 4-bit coverage (16 antialiasing levels). Larger
text uses its own glyphs rather than doubled pixels. Wrapping, alignment and
ellipsis use actual pixel widths. ASCII coverage and the `?` fallback for
unsupported Unicode characters remain unchanged.

Glyphs are blended into the existing RGB565 scratch canvas before each opaque
LCD blit. Field caching and popup restoration still apply. Static RAM remains
107,280 bytes; the application uses 109,476 of its 196,608 flash bytes. Song titles
use 24 pixels of height when they fit on one line and 48 when wrapped. The artist
and stale badge move up by 24 pixels for short titles on both screens; description
position stays fixed. The classic renderer also uses one- or two-line title
heights. Resizing clears exposed gaps and redraws moved fields, including after
metadata changes while the volume popup is visible.

Main text now uses a 24-pixel font, header text uses 20 pixels,
the footer uses 22 pixels, and the tuning heading uses 32 pixels. All generated
fonts use weight 400, with no bold glyphs. The glyphs are rasterized at these
native sizes; body text was increased from 20 pixels for readability. Small
8-pixel stale badges retain their existing size. Long titles wrap to two lines.
Descriptions use a 448×76-pixel area at y=210 on both screens, fitting up to three
24-pixel lines with two-pixel line spacing. Longer text is ellipsized. Tall fields
render in opaque horizontal bands using the existing scratch canvas; unchanged
fields still perform no LCD writes. Band-boundary rendering is tested against a
full-canvas reference, including a glyph split across bands.

## Revert to the previous fonts

From the project directory, build and upload the classic version over the same
ESP32 USB connection:

```sh
~/.platformio/penv/bin/pio run -e btt_player_classic -t upload
```

This environment sets `SOMAPLAYER_UI_FONTS=0` and retains subsequent layout fixes.
The initial classic build was verified byte-for-byte against the saved pre-font
image; use that snapshot below to restore the exact original layout too.
To switch back to antialiasing:

```sh
~/.platformio/penv/bin/pio run -e btt_player -t upload
```

The exact original binary is also preserved at
`artifacts/firmware/btt-player-before-fonts.bin`, with its SHA-256 in the adjacent
JSON file. It can be installed without rebuilding:

```sh
~/.platformio/penv/bin/python scripts/upload_display.py \
  --image artifacts/firmware/btt-player-before-fonts.bin
```

Close serial terminals before uploading. Automatic port selection requires one
connected ESP32 USB-UART adapter; otherwise supply `--upload-port` to PlatformIO
or `--port` to the Python uploader. Neither path requires ST-Link.

The preceding antialiased condensed version is also preserved. Restore it with:

```sh
~/.platformio/penv/bin/python scripts/upload_display.py \
  --image artifacts/firmware/btt-player-roboto-condensed.bin
```

Tuning now uses the Listening content layout, with a full-size 128×128 cover,
station name, title, artist and full-width description. The list has been removed;
the amber selection header, station counter, timeout bar and confirmation footer
remain. Content still uses cached opaque blits to avoid flicker. Playback status appears
only in the Listening header; the main-area status line is removed to provide
more spacing between the station name, title and artist.

## Previews

These are software-rendered previews using the actual glyph renderer, station
art and sample metadata, rather than photographs of the display:

- [Listening](design/fonts/listening.png)
- [Listening with a single-line title](design/fonts/listening-short-title.png)
- [Tuning](design/fonts/tuning.png)
- [Tuning with a single-line title](design/fonts/tuning-short-title.png)
- [Volume popup](design/fonts/popup.png)

## Assets and verification

The source font and its SIL Open Font License are in `assets/fonts`, downloaded
from [Google Fonts](https://github.com/google/fonts/tree/main/ofl/roboto).
`assets/fonts/manifest.json` records the source hash and generated sizes.
The checked-in `src/player_ui/Fonts.generated.h` needs no runtime font library.
To regenerate it, use Python with Pillow/FreeType:

```sh
python3 scripts/generate_ui_fonts.py
```

Portable renderer checks cover glyph bounds, clipping, alpha blending,
proportional widths, wrapping, truncation, Unicode fallback and footer layout:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -Iinclude -Isrc/player_ui tests/player/test_antialiased_fonts.cpp \
  -o /tmp/somaplayer-aa-font-tests
/tmp/somaplayer-aa-font-tests
```

The native, classic and render-diagnostic environments build successfully.
The upload integration tests also pass with the larger native-font image,
including image sealing, boot-engine programming and recovery from a lost ACK.
