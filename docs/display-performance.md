# FSMC display driver and hardware measurements

Measured on the connected BTT TFT35-E3 / STM32F207VCT6 on 23 November 2026.
This is **actual on-board timing**, not a host simulation or theoretical bus rate.
The normal `btt_player` firmware was restored, verified and restarted afterward.
ESP32 firmware was not flashed or altered during these measurements.

## Measured results

Cortex-M3 DWT cycle counter, nominal **120 MHz HCLK**, one warm-up plus **five
measured trials** per workload. Values below are means; raw cycle totals and
minimum/maximum timings are saved in the linked results. Both bus backends read
LCD ID **0x9488**; MCU device ID was 0x201f6411 with 256 KiB flash.

| Workload | GPIO backend | FSMC driver | Speedup |
| --- | ---: | ---: | ---: |
| Full 480×320 fill | 62.929 ms | 14.091 ms | 4.47× |
| 128×128 station cover | 6.756 ms | 1.901 ms | 3.55× |
| 64×64 station thumbnail | 2.095 ms | 0.446 ms | 4.69× |
| Title/artist text sample | 29.714 ms | 2.577 ms | 11.53× |
| Complete Listening view | 161.131 ms | 28.419 ms | 5.67× |
| Complete Tuning view | 188.925 ms | 32.932 ms | 5.74× |
| Tuning selection update | 98.684 ms | 15.009 ms | 6.58× |
| Volume update | 11.607 ms | 2.199 ms | 5.28× |

The GPIO backend retains the original software bus pulses and GFX character
rendering. Both backends use the same UI data, geometry and test workload; common
horizontal/vertical-line helpers use filled rectangles in both. Thus this is a
controlled backend comparison, not a timing capture of an older firmware binary.
FSMC text uses the new batched-character path, so its text/UI gains include that
rendering optimization as well as hardware bus transfers.

Station browsing now uses **partial selection updates** rather than a full-screen
clear on each detent. Combining the old GPIO full tuning redraw (~189 ms) with
the new FSMC partial update (~15 ms) reduces that rendering work by about **12.6×**.
The UI still caps redraw scheduling at 40 ms (25 Hz). These drawing measurements
exclude network latency, the 500 ms metadata debounce, and that scheduling wait.
They are not claims about complete metadata-fetch or station-switch latency.
Interrupts remain enabled; HSI clock tolerance and normal interrupt activity affect
wall-time accuracy. No CPU overclocking is used.

An initial FSMC pass without character batching measured text at ~13.194 ms and
full Tuning at ~56.973 ms. That bottleneck motivated the batched-character path.
Its [first-pass JSON](display-bench-unbatched-results.json) and
[raw RAM dump](display-bench-unbatched-results.bin) are retained.

## Driver

`src/ui/ParallelDisplay.cpp` defaults to FSMC asynchronous 16-bit 8080 transfers.
The pin mapping follows BIGTREETECH's reference driver: PD0/1/8/9/10/14/15 and
PE7–15 carry data; PD4=NOE/RD, PD5=NWE/WR, PD7=NE1/CS and PE2=A23/RS.
Since this is a 16-bit bus, external A23 corresponds to CPU address bit 24:
command register alias **0x60FFFFFE**, pixel/data alias **0x61000000**.

The pins use AF12 push-pull. Bank 1 is nonmultiplexed 16-bit NOR-style asynchronous
memory, writes enabled, extended read/write timing, no bursts and no WAIT signal.
The build explicitly enables `HAL_SRAM_MODULE_ENABLED`. Clock configuration stays
at the existing 120 MHz. Write ADDSET=1 / DATAST=7; read ADDSET=2 / DATAST=63.
These are conservative initial timings, not an attempt to run the panel at its
minimum datasheet cycle length.

Bulk fills/images stream volatile halfword stores into the data register. DSB
barriers drain posted transfers at command/pixel-run boundaries. The GPIO backend
keeps its original per-pixel barriers for comparison and fallback. Fast line
primitives use rectangular fills. Opaque ASCII text with the standard GFX font is
rendered as one rectangular pixel stream per character instead of a new display
window for each font pixel. Custom, transparent, extended and clipped glyphs use
the GFX fallback. The same classic font, scaling and cursor behavior are retained;
no framebuffer or second image buffer is needed.

The player now redraws just the station list, index, candidate cover/metadata and
on-air strip when browsing. Static mode header, divider and footer remain in place.
A full redraw was reserved for mode changes and recovery. This preserved encoder,
metadata and playback-control behavior while reducing drawing work.

## Reproduce

The benchmark is compiled from the actual player renderer and real bundled covers.
It switches between GPIO and FSMC in the same firmware, using the same strings and
layout. Initialization delays are excluded from measurements. Results are a
240-byte fixed-width structure in SRAM, exported as `displayBenchResults` for SWD.
The benchmark also shows its best-of-five timings on screen; the table above uses
means, so those numbers differ slightly.

```sh
pio run -e btt_display_bench -e btt_player -e btt_player_gpio
python3 scripts/measure_display.py --run \
  --json docs/display-bench-results.json --raw docs/display-bench-results.bin
```

The script requires the expected 256 KiB STM32F207 via ST-Link, flashes only that
display, waits for the benchmark, reads RAM and restores `btt_player`. If the
benchmark/readout fails, it restores `btt_player_gpio` instead. Flash verification
is required. OpenOCD logs are saved to `/tmp/somaplayer-display-openocd.log`.
Firmware hashes and capture time are included in the final JSON.

To inspect the saved result without accessing or flashing hardware:

```sh
python3 scripts/measure_display.py --dump docs/display-bench-results.bin
```

- [Final results with cycle counts, timing ranges and firmware hashes](display-bench-results.json)
- [Final raw SWD result](display-bench-results.bin)
- [Measurement script](../scripts/measure_display.py)

`btt_player` now defaults to FSMC. To restore software GPIO intentionally, flash
`pio run -e btt_player_gpio -t upload`. The standalone BTT bring-up/loopback builds
also compile against the new default driver. The measured matching ID and bus
operations validate hardware access; final visual appearance should still be
checked on the physical panel after restoration.

## Field composition and redraw isolation

The timing tables above predate the 51-station external artwork cache and the
subsequent field renderer. They should not be treated as timings for the current
UI. The benchmark's partial-selection/volume cases now change the candidate or
volume on each trial so field caches cannot turn those operations into no-ops.

The current player uses a reusable 48,384-byte RGB565 scratch canvas for completed
text fields, plus the existing 32 KiB cover cache. There is no full-screen MCU
framebuffer. It sends each changed field in one transfer, without first clearing
its LCD rectangle. Identical visible text/style is skipped; unchanged covers,
static labels, arrows, separators, and volume bars are left alone. Only initial
paint and a change between Listening/Tuning layouts clear the screen.

All 14 [hardware redraw-isolation checks](ui-redraw-checks.json) passed on the
STM32F207 display. Selected results:

| Update | Text fields written | Covers | Bars | Full redraws |
| --- | --- | ---: | ---: | ---: |
| Identical listening/tuning state | None | 0 | 0 | 0 |
| Artist only | Artist | 0 | 0 | 0 |
| Connecting → Playing | Status, message | 0 | 0 | 0 |
| Volume 42 → 43 | Percentage | 0 | 1 (partial fill) | 0 |
| Volume 43 → 44 | Percentage | 0 | 1 | 0 |
| Listening station change | Station, title, artist, description | 1 | 0 | 0 |
| Candidate artist only | Candidate artist | 0 | 0 | 0 |
| On-air station while tuning | None (on-air strip removed) | 0 | 0 | 0 |

These counters establish what the code sends to the LCD; visual flicker and
scanout tearing still require observing the physical display. The normal updated
`btt_player` was restored after the checks. Run them again with:

```sh
pio run -e btt_player -e btt_render_check
python3 scripts/check_ui_redraws.py --run
```

The description layout enlarged the scratch canvas from 38,400 to 48,384 bytes
to fit a 448×54 paragraph in one transfer. All 14 hardware checks passed again:
artist/status/volume updates leave descriptions untouched, and changing a
station/candidate updates its description along with the other changed fields.
