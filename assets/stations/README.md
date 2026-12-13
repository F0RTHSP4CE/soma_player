# Station covers and catalog

This directory contains a snapshot of all 51 SomaFM stations from the official
[channels.json](https://somafm.com/channels.json), standard MP3 playlists, and
original station cover images. These are station logos, not track album artwork.
Artwork belongs to its respective rights holders.

[manifest.json](manifest.json) records each station ID/name/description, source image URL,
SHA256, local original filename, playlist source URL, and four MP3 relays. The old
four JPEG design references are retained; the current generated pack uses the
originals named in the manifest.

`python3 scripts/download_stations.py` refreshes the station/playlist snapshot
and downloads missing original images. `python3 scripts/generate_station_art.py`
uses Pillow to resize them to 128×128 RGB565 and generates:

- `artwork.bin`: 1,675,264-byte external-flash pack (4 KiB header + 51 covers).
- `artwork.json`: offsets, CRC32 checksums, catalog digest, and complete pack SHA256.
- Shared station, description, stream, artwork, and LED-theme headers in `include`.
- `led-themes.json`: two cover-derived LED accent colors for each station.

Images are installed once into the display's onboard 8 MiB BoyaMicro SPI flash.
The player does not download covers at runtime. One 32 KiB RAM cache serves both
the listening cover and the subsampled tuning preview. See the
[integrated player guide](../../docs/integrated-player.md#station-art) for installation.
