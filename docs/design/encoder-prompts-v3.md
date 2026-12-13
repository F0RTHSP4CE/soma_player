# Encoder-only UI generation prompts

Date: 23 November 2026. Generated with the built-in image generation tool via the
[imagegen skill](/Users/andrey/.codex/skills/.system/imagegen/SKILL.md), not the CLI.
These prompts produce concept sheets, not firmware screenshots. The behavior
specification in [README.md](README.md) governs exact copy and interaction.

## Core sheet

Output: `encoder-core-v3.png`.
Supporting inserts: `../../assets/stations/groovesalad.jpg` and
`../../assets/stations/dronezone.jpg` (official bundled station originals).

```text
Use case: ui-mockup. Create a polished screen design contact sheet for SomaPlayer, a physical single rotary encoder internet radio with a 480x320 landscape display. This is SHEET 1 of 2: four screens in a clean 2x2 grid, each screen exactly 3:2 landscape aspect, flat front view, no device enclosure, no touch interaction. Warm black background, ivory readable type, restrained amber highlights, crisp simple graphics and fine vintage radio tuning tick marks. Large useful readable text optimized for a 3.5-inch TFT, no photoreal gloss. Thin exterior labels on light neutral sheet background.
Image reference 1 is official Groove Salad station cover supporting insert; image reference 2 is official Drone Zone cover supporting insert. Reproduce those exact artworks and lettering faithfully, not invented album art.
TOP LEFT label '01 Listening': top header 'SomaPlayer' and small LIVE indicator. Square actual Groove Salad cover left. To right large 'Groove Salad', genre 'Ambient & downtempo', smaller 'Live radio'. Bottom persistent horizontal segmented amber volume meter and numeric 'VOL 42%'. Below it footer exactly 'TURN  Volume     PRESS  Tune'. Footer is instructional text, not buttons.
TOP RIGHT label '02 Adjusting volume': same station, exact same cover and main geometry; in lower right replace genre area with dominant '58%' and small 'VOLUME'; longer amber meter matching58percent. Footer 'TURN  Volume     PRESS  Tune'. This is a temporary volume emphasis state of Listening, NOT a volume settings page.
BOTTOM LEFT label '03 Tuning': obvious amber heading 'TUNING' with '02 / 04'. Left square official Drone Zone cover, below small 'PREVIEW'. Right three plain text station rows 'Groove Salad', 'Drone Zone', 'Secret Agent', with Drone Zone singled out by an amber left marker and amber text; no rounded boxes or tappable rows. Under rows description 'Atmospheric space music'. Small status 'On air: Groove Salad'. Bottom footer 'TURN  Station     PRESS  Confirm'. Browsing does not interrupt the old station, PREVIEW isn't a play button. A fine amber tuning scale along the lower edge is decorative.
BOTTOM RIGHT label '04 Changing station': same player geometry, official Drone Zone cover, large 'Drone Zone', status 'Connecting to stream...' with small minimalist activity indication. 'VOL 58%'. Footer 'TURN  Volume     PRESS  Tune'. This is after encoder click confirmed station.
DO NOT include on-screen buttons, sliders with handles, gears, touch navigation, favorites, play/pause buttons, Wi-Fi forms, password fields, settings, keyboards, extra physical knobs, invented track metadata. All four screen footers must be legible. Deliver one large sharp 2x2 screen sheet.
```

## Core sheet status correction

Edit target: first generated core sheet. The corrected output replaces that draft
at `encoder-core-v3.png`; this does not replace any older v1/v2 design asset.

```text
Use case: precise-object-edit / ui-mockup. The image is a four-panel contact sheet for an encoder-only radio. Fix ONLY the status badge in the BOTTOM RIGHT '04 Changing station' panel: replace its amber 'LIVE' badge at top right with a legible amber 'CONNECTING' status badge, widening the badge leftward only as necessary to fit. The station is not live while connecting. Keep ALL other text, graphics, artwork, panel labels, layout and colors exactly unchanged. Do not alter other panels or their LIVE/TUNING labels. This is a correctness fix to the existing UI mockup, not a redesign.
```

## Status sheet

Output: `encoder-status-v3.png`.
Style reference: core sheet. Supporting insert: official Groove Salad original.

```text
Use case: ui-mockup. Create SHEET 2 of 2 for the encoder-only SomaPlayer radio. Reference image 1 is the approved CORE SCREEN STYLE reference; match its warm black, ivory typography, amber accents, thin amber dividers, segmented read-only volume meter, spacing and identity closely. Reference image 2 is official Groove Salad cover, supporting insert. Deliver a crisp high-resolution 2x2 contact sheet with four separate 3:2 landscape display mockups, exterior small black labels on a light ivory sheet, flat front views. Each represents a 480x320 display, not a touchscreen app.
TOP LEFT exterior label '05 Starting': inside display large 'SomaPlayer', restrained vintage tuning tick scale, main 'Connecting to Wi-Fi...', secondary 'Starting radio automatically'. No station artwork needed before player state arrives. Footer 'Please wait'. No progress percentage or form.
TOP RIGHT exterior label '06 Wi-Fi unavailable': normal player layout with official Groove Salad artwork on left, 'Groove Salad' at right, amber status 'Wi-Fi disconnected', smaller 'Reconnecting automatically...', volume meter 'VOL 42%'. Footer 'TURN  Volume     PRESS  Tune'. Header status is 'OFFLINE', never LIVE. NO retry/settings buttons.
BOTTOM LEFT exterior label '07 Station unavailable': same cover/layout, 'Groove Salad', amber status 'Stream unavailable', smaller 'Retrying automatically...', secondary 'Press to choose another station', volume meter 'VOL 42%'. Footer 'TURN  Volume     PRESS  Tune'. Header status 'RETRYING', never LIVE.
BOTTOM RIGHT exterior label '08 Player link unavailable': header 'SomaPlayer', status 'LINK LOST'. Prominent 'Player link lost'. Secondary 'Reconnecting to ESP32...'. A small dimmed official Groove Salad thumbnail with text 'Last known: Groove Salad'. Status 'Audio may still be playing'. Footer 'Waiting for player connection'. Do NOT display an active volume meter or promise commands were applied during UART link loss.
This product has no configuration: Wi-Fi is compiled into firmware. Everything uses one physical push encoder: turn volume; press enters tuning; turn station; press confirms. Thus every panel MUST have NO on-screen buttons, no touch navigation, no gear, no favorites, no play/pause controls, no password fields or keyboard, no selectable retry actions. No invented song metadata, no speaker enclosure, no physical control drawings. Keep clear legible screen text. Station artwork must remain faithful to the original supplied artwork.
```

