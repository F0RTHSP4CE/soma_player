# Web panel

On the player's Wi-Fi network, open `http://<player-ip>/`. The ESP32 serves the
panel on port 80. Find the IP address under **About** on the display or with the
`status` command on the USB console. Use the IP address shown by the player.
Any device that can reach the panel can control playback.

## Host simulator

Run the same panel locally with Python 3 and open `http://127.0.0.1:8080/`.

```sh
python3 scripts/simulate_web_panel.py
```

Use `--port 8081` to choose another port. The simulator serves the real panel,
station catalog, covers, and font. It simulates tuning and track information
without streaming audio, and resets its station, volume, and EQ on restart.

## Plan

1. Serve the panel from the ESP32 on port 80. Bundle the HTML, CSS, JavaScript,
   Roboto, and existing station covers into the firmware.
2. Share the station, gain, and EQ controls with the display UART. Keep the
   HTTPS metadata and MP3 playback tasks independent of HTTP requests.
3. Use the display's dark, ivory, amber, and teal palette. Put a station list
   with cover previews beside the listening and audio controls. Stack the panels
   on narrow screens.
4. Verify the firmware targets, host regressions and browser interactions.
   Check on the assembled player that the browser and display follow each
   other's changes and that station and EQ settings survive a reboot.

## Controls

- Hover over a station or focus it with the keyboard to see its description
  beside the cover while the current station plays. Click, tap, or press Enter
  to tune it. The current station is highlighted and restored on boot.
- Adjust **Volume** from 0% to 100%. The player boots at its usual 10%.
- Adjust **Bass** (120 Hz), **Mid** (1 kHz), or **Treble** (3.5 kHz) in 1 dB steps
  from −12 to +12 dB. The player saves an edit when you release the slider or
  adjust it with the keyboard. **Reset to flat** saves 0 dB for all three bands.

The browser reads current state every second while idle. The display receives
web changes on its next regular UART state broadcast. Both use the same player
settings, including the saved station and EQ.

## HTTP interface

| Method and path | Response or action |
| --- | --- |
| `GET /` | Web panel |
| `GET /api/stations` | Stations in encoder order, with stable IDs, display names, and descriptions |
| `GET /api/state` | Selected station, playback status, track information, signal, volume and EQ |
| `POST /api/state` | Apply one JSON command and return current state |

Send POST requests with `Content-Type: application/json`. The body accepts one
of these commands.

```jsonl
{"station":"dronezone"}
{"volume":42}
{"band":0,"db":3}
{"eq":[0,0,0]}
```

EQ band indices and array positions are Bass, Mid, and Treble in that order.
The single-band command keeps the other two current gains. Invalid commands
return an HTTP error with a JSON `error` message.
