# Printable vintage radio enclosure concept

Appearance concept for SomaPlayer, 22 November 2026. The enclosure must be 3D printable. The concept image is an appearance reference, not a dimensioned CAD model or a verified printable assembly.

Hardware update: the project now uses a separate ESP32-S3 and BIGTREETECH TFT35-E3 V3.0 display. The render predates this change. Its 4-inch screen opening and knob positions must be revised around the BTT board's actual dimensions and existing encoder. See the [current architecture](../../hardware-architecture.md).

## Current control requirement (23 November 2026)

The user now requires **one push encoder**: turn for volume, press to enter station
tuning, turn to browse, press again to confirm. The touchscreen is unused. This
supersedes the two-knob layout in both renders and the historical text below.
Keep the printed vintage style and no-speaker cabinet, but use the actual BTT
3.5-inch display outline and its existing encoder when designing the new fascia.
Wi-Fi is configured at compile time; there are no on-device settings controls.
Current screens are in the [encoder UI design](../README.md). These enclosure
images have not yet been regenerated or turned into dimensioned CAD.

## Historical appearance

A compact radio-style player with a rounded espresso-brown printed shell and warm ivory front fascia. The current working assumption is external audio with no integrated speaker, following the user's preference; the audio output method remains undecided. Center the 4-inch landscape touchscreen above exactly two physical rotary knobs: Tuning on the left and Volume on the right. Remove the speaker grille and its cabinet space. The Player screen retains the real station cover. Separately printed ivory knobs have ribbed edges for grip and contrasting index marks.

The two knobs and vintage proportions provide the radio character. Finishes should be achievable with filament colors and separate parts; wood veneer, metal casting, and simulated wood grain are not required.

## Proposed printable construction

- Main shell: a rounded sleeve open at the front and rear, with a flat base and no trapped internal supports.
- Front fascia: a separate flat part with a centered display opening and two control holes underneath. Print flat with openings along the build direction; use a shallow chamfered bezel rather than a deep unsupported lip. No speaker grille or decorative imitation grille.
- Knobs: separate parts printed with shaft axes vertical. Final shaft bores and retention depend on the selected encoders or potentiometers.
- Rear cover: a separate flat plate, screwed to accessible bosses or captive hardware, with ventilation slots and an opening for a USB-C extension or breakout mounted near the back. Direct access to the board's own USB connector depends on its mounting orientation.
- Electronics supports: separate or accessible brackets for the screen PCB, controls, and eventual audio output hardware, with wiring clearance and access for servicing. Keep the rear cover replaceable so the chosen audio connector can be added later.
- Feet: small separate parts or provision for stick-on feet.

Starting CAD targets, subject to printer/material calibration: approximately 2.4–3 mm shell walls, short bridges, filleted internal corners, and small test coupons for mating fits. These are proposed values, not verified printer settings. Select shell orientation after checking overhangs in the slicer; split the shell further if its overall size or geometry exceeds the printer's capabilities.

Do not add unsupported decorative undercuts, snap-fit assumptions, or dimensions based only on the render. Keep screw access clear and mount controls so turning forces are carried by the enclosure rather than the display board.

## Controls

Physical tuning and volume controls are required. Rotary encoders are a candidate, not a selected electrical design. Tuning can browse/select stations; Volume can adjust the software level. Push actions and station-selection behavior remain to be specified. GPIO availability must be checked on the actual board before choosing the controls or an optional I/O expander.

## External audio

The likely absence of an integrated speaker changes the output hardware plan. Choose between an appropriate line output for powered speakers/an amplifier, a headphone output with its own suitable driver, or another supported external output before defining the rear cutout and volume behavior. The original onboard speaker amplifier does not establish a ready-made line or headphone output. The USB-C opening in the render represents power/programming access; it does not promise USB audio. Connector selection, DAC/driver hardware, and GPIO compatibility are still open.

## Before making printable CAD

Measure the board outline, display opening, USB connector, mounting holes, touch clearance, control shafts, and selected audio output hardware. Confirm the printer build volume, assembly clearances, wiring routes, Wi-Fi antenna clearance, and rear connector positions. Then create dimensioned CAD, inspect the sliced parts, and print fit samples before a full enclosure.

## Deliverables

- [Current compact enclosure without an integrated speaker](vintage-radio-concept-v2.png)
- [Earlier speaker enclosure concept](vintage-radio-concept.png)
- [Image generation prompt](prompt.md)

The concept uses the built-in image generation tool and the existing Player mockup as a screen reference.
