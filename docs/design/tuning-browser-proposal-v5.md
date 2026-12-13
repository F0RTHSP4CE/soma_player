# Tuning station-browser layout

23 November 2026. Accepted by the user and implemented in `btt_player`.
Encoder behavior and UART protocol are unchanged; physical display verification
is pending. The filename retains the original proposal revision for continuity. Generated with the built-in image generation tool
using the [imagegen skill](/Users/andrey/.codex/skills/.system/imagegen/SKILL.md).

Preview: [tuning-browser-proposal-v5.png](tuning-browser-proposal-v5.png).

## Accepted change

Give Tuning a selection-oriented composition that is immediately distinct from
Listening:

- Full-width amber mode banner with black `SELECT STATION` text and station index.
- Left column: previous, selected and next station. A solid amber band and pointer
  mark the selected row; unselected rows remain muted. Rows are encoder selection
  indicators, not touch targets.
- Right column: selected station's smaller official cover, name, current title and
  artist. Missing/loading/last-known metadata uses the existing defined states.
- Separate bottom `ON AIR: …` strip identifies the still-audible station.
- Footer: `TURN Browse    PRESS Confirm`.
- Remove the Listening volume meter, percentage and SomaPlayer brand header from
  this mode. The amber banner, list and selection band carry the distinction.

At 480×320, reserve roughly y=0–42 for the banner, x=8–200 for the station list,
a divider at x=204 and x=216–472 for candidate information, y=260–282 for the on-air strip and y=292–312
for encoder instructions. Use a 64×64 candidate cover near x=216/y=56, candidate
name beside it, and separate readable title/artist regions below. Wrap/ellipsize
long names and track text instead of overlapping the list. The image is a concept;
these logical dimensions govern firmware layout.

Keep all accepted interaction rules: browsing does not switch audio, artist/title
belong to the candidate, pressing confirms, idle timeout cancels, and there is no
touch input or on-device configuration. This replaces the
Tuning panel only; Listening and recovery views keep their current designs.

## Implementation

`src/player_ui/main.cpp` draws the amber header and selected row with black text,
the adjacent-station context with wrapping at the ends of the compiled list, and
a dedicated metadata pane. The existing 128×128 flash artwork is sampled directly
to 64×64 without another asset set or framebuffer. Title/artist refresh clears
only its pane and the on-air strip; it does not erase the selector or thumbnail.
Long text wraps/ellipsizes to fixed column widths. If no station is playing, the
strip says `SELECTED` instead of claiming `ON AIR`.

Both `btt_player` and the retained `btt_ui_poc` compile after extending the shared
bitmap blit function. Listening, encoder decoding, tuning confirmation/cancellation
and audio firmware behavior are unchanged. Flash the display with
`pio run -e btt_player -t upload` to check the new layout on hardware.

## Exact generation prompt

Style reference: `encoder-core-v4.png`. Supporting artwork insert:
`../../assets/stations/dronezone.jpg`. Metadata text is a captured illustrative
snapshot rather than live information at viewing time.

```text
undefined
```

