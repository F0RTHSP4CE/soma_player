# Encoder-controlled player UI

Implementation update, 26 November 2026: Tuning now follows the Listening
content layout, with a full-size cover, station name, title, artist and description.
The station list has been removed. The amber selection header, station counter,
timeout bar and encoder confirmation footer remain. See the current
[software-rendered tuning preview](fonts/tuning.png) and
[firmware guide](../integrated-player.md). The proposals below are historical.

Current design: 23 November 2026. These are appearance and interaction proposals,
not screenshots of implemented firmware. They replace the earlier touch-based
screen inventory and setup flows.

## Interaction

The BTT TFT35-E3 V3.0 is a **480×320 landscape display only**. Its touchscreen is
unused. One push encoder controls the player:

| State | Turn | Short press |
| --- | --- | --- |
| Listening, including volume emphasis | Adjust volume | Enter Tuning |
| Tuning | Browse candidate stations | Confirm candidate and return to Listening |
| Connecting / stream unavailable / Wi-Fi unavailable | Adjust volume | Enter Tuning |
| Initial boot / UI serial link unavailable | No commands until player state arrives | No commands until player state arrives |

There are no settings menus, Wi-Fi setup screens, favorites, on-screen buttons,
keyboards, touch navigation, or separate play/stop actions. Wi-Fi SSID and password
are compiled into the ESP32 firmware from the local ignored credentials header.
Station presets, initial station, and startup defaults are compiled in. No runtime
configuration or persistence system is required by this design. Volume zero is
mute; turning up restores sound. Do not assign an undocumented long press.

On boot, start the configured station automatically when Wi-Fi and the stream are
available. The ESP32 owns playback state; the display reflects acknowledged state.
The initial implementation is now available as `s3_player` / `btt_player`; see the
[integrated firmware guide](../integrated-player.md). Combined hardware testing is
pending. The mockups remain appearance references rather than firmware screenshots.

Proposed interaction details for implementation:

- Clockwise increases volume or moves to the next station. Volume changes by one
  percentage point per encoder detent, clamped to 0–100; no volume wrapping.
- Volume changes emphasize the percentage and meter for 1.5 seconds, then restore
  the standard Listening composition. Title and artist remain visible throughout;
  volume emphasis never replaces them. The encoder's behavior stays the same.
- Enter Tuning with the current station highlighted. Browse a compiled station
  order, wrapping at its ends. Display the candidate's artwork, current track title and artist.
- Keep the current station playing while browsing. The on-air strip has been
  removed to make room for the candidate description. Do not request another stream yet.
- Press once to commit the candidate. If it is the already playing station, simply
  return to Listening without reopening the stream. Otherwise show Changing
  station immediately, then live state after ESP32 confirmation.
- Proposed cancellation: ten seconds without encoder activity exits Tuning and
  discards the preview. This timeout never confirms a candidate automatically.
- Wi-Fi and stream recovery are automatic. Selecting another station remains
  available during a network/stream error; indicate a pending selection honestly.
- If the UI serial link is lost, keep audio running on the ESP32 and reconnect
  automatically. Do not claim volume/station changes were applied. On recovery,
  request authoritative state; discard unacknowledged stale input.

## Appearance

Use a warm black background, ivory primary type, muted gray secondary type and
amber accents. Fine tuning-scale ticks provide a restrained vintage radio feel.
No animated visualizer or fake radio frequencies. The appearance should suit the
printed vintage enclosure without relying on textures or expensive redraws.

Listening uses a 32-pixel header, a square 128×128 station cover near x=16/y=56,
station name and separate song-title/artist lines to its right, a volume area
around y=216–268, and an instruction
footer near y=288. Keep margins of roughly 16 pixels and primary station type
around 24–26 pixels, track title around 20–22, and artist around 16–18.
Reserve separate fixed regions for title and artist; wrap each to at most two
lines and ellipsize overflow. Reduce station-name emphasis to fit actual track
information rather than hiding it. Exact geometry can be tuned on hardware. Footers are plain text,
never button-shaped hit targets.

The persistent Listening hint is `TURN  Volume     PRESS  Tune`. Tuning changes
that hint to `TURN  Browse     PRESS  Confirm`, uses a full-width amber `SELECT STATION`
header with black text, and shows a selected/total station counter. Tuning uses
a highlighted three-row station list on the left and a separate preview pane
on the right; it has no Listening volume meter or SomaPlayer header. Distinguish the modes with text and
layout as well as color. The volume meter is read-only, with no draggable handle.
At 0%, show `MUTED` clearly. Track title and artist are required information on
both Listening and Tuning when metadata is available; a genre or `Live radio`
label is not a substitute for known track details. Never invent missing metadata.

## Track title and artist

**Listening:** show the currently audible station name, current track title, and
artist as distinct readable fields beside the station cover. Keep title and
artist visible during encoder volume adjustment. Do not replace station artwork
with per-track album art. Metadata describes the broadcast and can lead buffered
audio slightly; it is not sample-accurate playback timing.

**Tuning:** show the highlighted candidate's own current title and artist, even
while a different station continues playing. Use the accepted station-browser
layout: five station rows on the left with a central amber selection band and
no navigation triangles. A 64×64 candidate cover and station name sit at the
top right, followed by a four-line description in the normal size-2 font, then
title/artist below. Descriptions use muted teal on both Listening and Tuning,
distinct from white titles and grey artists. The on-air strip and redundant track heading have been removed. The header counter
and `TURN Browse / PRESS Confirm` footer establish the browsing mode. A station's genre never
occupies the required title/artist area when those fields are known.

**States:** show `Loading track info…` immediately when an uncached station is
highlighted; never leave the previous candidate's track underneath the new name.
When only one field exists, show it and mark the other unavailable. Show
`Track info unavailable` on a failed/unsupported lookup. Cached information may be
shown with `Last known` when stale/offline; do not label stale data as live. Error
and UART-link-loss states can retain explicitly last-known metadata if space
permits; their existing recovery messages take priority.

**Proposed data flow:** ESP32 manages metadata for the playing station and a
separate candidate lookup. Candidate browsing must not retune playback. Debounce
selection by about 500 ms, cancel superseded work, cache by station ID, and include
station ID, request ID, artist, title, fetch time and freshness/error state in UART
responses. Discard late responses for a previous highlight. A preview response
never changes the player's committed station. Separate metadata work from audio
feeding so DNS/HTTP/stream probes cannot starve decoding. Fetching covers remains
unnecessary. The ESP32 fetches HTTPS JSON metadata independently from the MP3
connection, so it does not need to open a second audio stream for a preview.

**Selected metadata source (user-confirmed, 23 November 2026):**
`https://somafm.com/songs/<station-id>.json`. The user confirms that **`songs[0]`
is the currently playing broadcast track**, with separate `title` and `artist`
fields. `album` and `date` are optional additional information; `date` is not a
track duration or playback position. Validate the returned root station `id`
before associating a response with its request. An empty `songs` array or missing
fields uses the loading/unavailable states described above.

A direct GET of [the Groove Salad feed](https://somafm.com/songs/groovesalad.json)
was verified to return the expected station ID and first-song fields. Use the
same URL pattern with compiled preset IDs, including `dronezone`, `secretagent`
and `deepspaceone`. This source replaces the earlier unresolved preview-source /
ICY-probe proposal. Current playback may use the same JSON source for consistent
separate title/artist fields; ICY parsing is not required for this feature.

Proposed initial refresh policy: refresh the playing station every 15 seconds;
fetch the highlighted candidate after 500 ms without encoder movement, reusing a
cache entry younger than 15 seconds. Refresh the candidate while Tuning remains
open and avoid duplicate requests when it is also the playing station. Fetch
only the playing and highlighted stations, not the entire station list. Use
bounded HTTPS timeouts, bounded JSON parsing and retry backoff. A feed failure
must not interrupt audio or station tuning. The initial transport is implemented in `s3_player` using verified HTTPS and a
separate metadata task; combined hardware testing is pending. Earlier discovery that the general API information
page announces closure does not change the user's chosen feed contract; preserve
error handling rather than treating the feed as guaranteed available.

The v4 mockup uses captured examples, not claims about what is playing now:
Groove Salad — `Juno (Stoned By Klangstein)` / `Thomas Lemmer With Setsuna`;
Drone Zone — `Isotope` / `Sam Rosenthal` (the source title includes a longer mix
suffix; the image illustrates a shortened display title).

## Station covers

Use the **actual SomaFM station artwork**, preloaded on UI-side storage and keyed
by stable station ID. No runtime cover downloads. Existing originals and source
manifest are in [assets/stations](../../assets/stations/README.md). The four stations
in these concepts are examples, not a limit on the eventual compiled preset list.

Listening shows the committed station's cover. Tuning shows the candidate cover.
A missing asset gets a
neutral station-name fallback; it must not replace an available official image.
Preserve aspect ratio and original artwork. A 128×128 RGB565 image requires 32,768
bytes if fully buffered; prefer scanline/tile drawing as needed on the STM32.
Avoid redrawing artwork on every volume tick. An SD card is not a requirement
solely for covers. All 51 covers are now stored in onboard SPI flash and read
into a single 32 KiB image cache. Screenshots are concept references; the bundled originals govern artwork.

## Complete screen and state inventory

There are **two interactive views** plus display states. All states are listed
below; there are no hidden setup or configuration screens.

| ID | View / state | Content and behavior | Sheet |
| --- | --- | --- | --- |
| 01 | Listening | Official cover, station, current track title and artist, description, volume and encoder hint | Core |
| 02 | Adjusting volume | Same view, title/artist retained, 1.5-second emphasis on percentage and meter | Core |
| 03 | Tuning | Five station rows, candidate cover, selected/total, candidate title/artist and description; press commits | Core |
| 04 | Changing station | Committed cover/name, connecting status and candidate metadata if fresh; return to live state automatically | Core |
| 05 | Starting | SomaPlayer identity and connecting/waiting status; no setup action | Status |
| 06 | Wi-Fi unavailable | Retain committed cover/name, `Wi-Fi disconnected`, automatic reconnect; tuning still available | Status |
| 07 | Station unavailable | Retain station and volume, `Stream unavailable`, automatic retry; press to choose another | Status |
| 08 | Player link unavailable | `Player link lost`, automatic UART reconnect, cached station marked last known, no applied-state claims | Status |

First boot uses the same Starting state as subsequent boots. Buffering reuses
Changing station / Listening status. A missing cover or metadata is a fallback
within its existing view. Missing Wi-Fi credentials reuse Wi-Fi unavailable: configure them through the
ESP32 USB serial console (`wifi` at 115200 baud). No on-device configuration
screen is added. Tuning describes the candidate independently of
playback status. Connected station selection then uses state 04.

## Current image deliverables

- [Accepted Tuning browser layout](tuning-browser-proposal-v5.md) — implemented in `btt_player`; replaces the Tuning panel in the core sheet below.
- [Core screens: Listening, Volume, Tuning, Changing station](encoder-core-v4.png)
- [Status screens: Starting, Wi-Fi loss, Stream failure, UART link loss](encoder-status-v3.png)
- [Exact built-in generation prompts](encoder-prompts-v4.md)

The two current sheets cover all eight inventory states. The specification above
governs exact behavior if generated artwork differs. The initial encoder UI implementation is documented in the
[integrated firmware guide](../integrated-player.md); font and exact pixel styling
remain simpler than these generated appearance references.

## Superseded images

The original concepts are retained as history. Their touch controls, settings,
favorites, setup and recovery buttons **do not describe the current design**:

- [Encoder core before track metadata](encoder-core-v3.png)
- [Previous generation prompts](encoder-prompts-v3.md)
- [Earlier listening](01-listening-v2.png), [original listening](01-listening.png)
- [Removed setup flow](02-setup.png)
- [Removed settings flow](03-settings.png)
- [Earlier recovery flow](04-recovery.png)
- [Earlier prompts](prompts.md)

The [enclosure concept](enclosure/README.md) also predates the one-encoder decision.
Its vintage style remains relevant, but its two-knob layout is superseded.
