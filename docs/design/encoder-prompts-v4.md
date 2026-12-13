# Encoder UI metadata revision prompts

Date: 23 November 2026. Built-in image generation tool via the
[imagegen skill](/Users/andrey/.codex/skills/.system/imagegen/SKILL.md).

Output: `encoder-core-v4.png`. Edit target: `encoder-core-v3.png`.
Supporting inserts: official Groove Salad and Drone Zone originals in
`../../assets/stations/`. The recovery sheet `encoder-status-v3.png` remains current.
Track/artist examples are captured snapshots, not live-at-viewing-time claims.
Metadata transport is implemented in `s3_player`, pending integrated hardware verification; the user has selected SomaFM's `/songs/<station-id>.json` feeds, with `songs[0]` as the current track. See the design README.

## Exact prompt

```text
Use case: ui-mockup edit. Redesign the four-panel SomaPlayer CORE screen sheet to add current song TITLE and ARTIST as REQUIRED first-class information on both Listening and station Tuning. Image 1 is the EDIT TARGET and style/layout reference. Image 2 and Image 3 are exact official Groove Salad / Drone Zone station cover inserts; faithfully preserve the original artwork and lettering. Save as a new revision, not the old concept.
Retain 2x2 grid of flat landscape screens with exterior labels, warm black background, ivory clear text, amber accents, read-only segmented volume meters, fine radio scale motif. No touch controls, no configuration, no settings, no play/pause button, no favorites.
Panel 01 'Listening': header SomaPlayer with LIVE badge. Exact Groove Salad cover left. Right column station name 'Groove Salad' slightly smaller to make room. Small amber label 'NOW PLAYING'. Then a prominent song title on TWO readable lines 'Juno' and '(Stoned By Klangstein)', then artist on TWO readable lines 'Thomas Lemmer' and 'With Setsuna'. No genre text occupying this space. Volume meter and 'VOL 42%' near bottom, footer 'TURN  Volume     PRESS  Tune'.
Panel 02 'Adjusting volume': same cover, station, exact full song title AND artist as Panel01, all still readable. Show '58%' as a small amber emphasis aligned with volume area; do not replace or obscure title and artist with a huge percentage. Meter58%, footer same. Volume indication must not displace song metadata.
Panel03 'Tuning': header SomaPlayer with TUNING and '02 / 04'. Left actual Drone Zone cover with small PREVIEW label below. Right column: prominent selected station 'Drone Zone'; small amber 'PLAYING ON THIS STATION'; then title 'Isotope' and artist 'Sam Rosenthal' on separate generous lines. Below smaller secondary 'On air: Groove Salad', clearly indicating that current audible station remains Groove Salad until encoder click. Remove the three-row neighboring-station list to prioritize selected station title/artist; the index and fine tuning scale provide browsing context. Footer 'TURN  Station     PRESS  Confirm'. This panel's song belongs to Drone Zone, NOT to Groove Salad. No loading spinner over this populated example.
Panel04 'Changing station': header with CONNECTING, never LIVE. Official Drone Zone cover, station 'Drone Zone', 'Connecting to stream...'. Below small 'On this station' and 'Isotope' / 'Sam Rosenthal', as live broadcast metadata of selected station, not a claim audio is already connected. Meter 'VOL 58%', same listening footer.
These title/artist pairs are illustrative captured metadata snapshots, not promises about what is live at viewing time. Preserve all supplied artist/title spelling. Maximize text clarity at logical480x320. Add no fabricated progress bars, playback time, track length, or album covers. Station covers remain station artwork. Return one complete legible four-screen contact sheet.
```

