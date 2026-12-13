# Display driver

`src/ui/ParallelDisplay.cpp` drives the TFT35-E3 16-bit 8080 bus through FSMC.
PD0/1/8/9/10/14/15 and PE7–15 carry data; PD4=NOE/RD, PD5=NWE/WR, PD7=NE1/CS,
and PE2=A23/RS. With a 16-bit bus, external A23 corresponds to CPU address bit 24:
command register alias `0x60FFFFFE`, pixel/data alias `0x61000000`.

Pins use AF12 push-pull. Bank 1 uses nonmultiplexed 16-bit NOR-style asynchronous
memory with extended read/write timing, no bursts or WAIT signal. At 120 MHz,
write ADDSET=1 / DATAST=7 and read ADDSET=2 / DATAST=63. The build enables
`HAL_SRAM_MODULE_ENABLED`.

Initialization reads D3 for ILI9488/ST7796S and D4 for NT35310, then applies the
BTT panel initialization and orientation. Unknown IDs use the common landscape
initialization and do not establish the panel type.

Pixel fills and RGB565 blits write directly to FSMC, with a data synchronization
barrier after transfers. Opaque built-in glyphs batch their pixels; clipped,
transparent and custom GFX glyphs use the standard GFX path.

The player renders antialiased text into reusable offscreen bands before blitting.
Field caching skips unchanged text, and changing volume/countdown edges are
patched without repainting the full view. Artwork is cached independently.
There is no full-screen framebuffer. See [fonts](ui-fonts.md) and
[display behavior](integrated-player.md#display-rendering).
