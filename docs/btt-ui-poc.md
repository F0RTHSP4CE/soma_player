# BTT display and UART bring up

For the integrated player, use **btt_player + s3_player**, not the standalone
tests below. See [integrated wiring and flashing](integrated-player.md).

Two independent firmware targets establish the new UI hardware and serial connection. They do not yet control music playback:

- `btt_ui_poc`: STM32F207VCT6 on the BTT TFT35-E3 V3.0. Shows SomaPlayer, LCD controller ID, encoder count, button state/press count, and UART link status.
- `s3_uart_poc`: a standalone ESP32-S3 UART ping responder with USB-UART diagnostics. It does not connect to Wi-Fi or play audio.

The existing `s3_pwm_poc` remains the audio test confirmed by the user. The new default `s3_i2s_poc` adds PCM5102A output on GPIO5/6/7 and awaits hardware confirmation; see [I²S wiring and flashing](s3-i2s-poc.md). Flashing `s3_uart_poc` temporarily replaces that program; restore it using `pio run -e s3_pwm_poc -t upload` when finished.

## ST Link wiring and power

Disconnect the BTT board's EXP ribbon cables from any printer/controller. Power off while wiring. Supply the BTT with regulated **5 V and GND** through either its dedicated POWER connector or the RS232 power pins described below; use one power feed.

Connect the programmer to the board's labeled **SWD** connector, not RS232 or UART4:

| ST-Link signal | BTT SWD signal |
| --- | --- |
| SWDIO | SWDIO |
| SWCLK | SWCLK |
| GND | GND |
| NRST | RST, recommended for reliable reset/recovery |
| VTref, if present as a voltage-sense input | 3.3V |

The board's SWD 3.3V pin is a reference from the powered board. Some clone programmers label a **power output** as 3.3V instead of providing a sense input; do not tie that output to the separately powered board's 3.3V rail. Use the board's own 5 V power supply rather than powering its LCD through the programmer.

Manufacturer reference: [BTT connector pinout](https://github.com/bigtreetech/BTT-TFT35-E3-V3.0/blob/master/Hardware/BTT%20TFT35-E3%20V3.0PIN.jpg).

## Build and flash the display

Run from the project root:

```sh
pio run -e btt_ui_poc
pio run -e btt_ui_poc -t upload
```

The upload uses ST-Link/OpenOCD over SWD. No serial port or SD card is needed for the display firmware. Firmware is linked at **0x08000000**, uses the correct **256 KB flash / 128 KB system RAM** limits, and replaces the existing application/bootloader as necessary. The user has explicitly authorized replacement of the existing BTT firmware; no backup is required.

The board uses the pinned STM32 Arduino generic F207VC variant's internal-HSI PLL clock at 120 MHz. This avoids assuming an external-crystal frequency. It is adequate for initial display/encoder/UART testing; clock accuracy should be measured if UART reception is unreliable.

Expected display after reset:

- SomaPlayer title and STM32F207VCT6 identification.
- Encoder count changes as the knob turns; four quadrature transitions count as one step.
- Button state changes and press count increases after debounce.
- USART2 initially says it is waiting for ESP32.
- LCD ID and red/green/blue bars appear at the bottom.

## Display implementation

[ParallelDisplay.cpp](../src/ui/ParallelDisplay.cpp) now drives the 16-bit 8080 display bus through hardware FSMC by default, with a GPIO fallback retained for diagnostics. See [driver details and on-board measurements](display-performance.md). It does not allocate a full 480×320 framebuffer. LCD readback checks D3 for ILI9488/ST7796S and D4 for NT35310. The common BTT initialization values are applied with the appropriate detected orientation. Unknown IDs use the common ILI9488/ST7796 landscape initialization as a best-effort fallback; an unknown ID is not confirmation of the panel type.

The pin assignment and panel-register values follow BTT reference sources at commit `3c46b699ca7c265e3ce5c6bf5964f956a6bdb36a`:

- [STM32 parallel bus pins](https://github.com/bigtreetech/BIGTREETECH-TouchScreenFirmware/blob/3c46b699ca7c265e3ce5c6bf5964f956a6bdb36a/TFT/src/User/Hal/stm32f2_f4xx/lcd.c)
- [Supported panel drivers](https://github.com/bigtreetech/BIGTREETECH-TouchScreenFirmware/tree/3c46b699ca7c265e3ce5c6bf5964f956a6bdb36a/TFT/src/User/Hal/LCD_Driver)
- [TFT35 display and encoder pins](https://github.com/bigtreetech/BIGTREETECH-TouchScreenFirmware/blob/3c46b699ca7c265e3ce5c6bf5964f956a6bdb36a/TFT/src/User/Variants/pin_TFT35_V3_0.h)
- [UART driver: USART2 TX PA2 / RX PA3; earlier UART4 TX PC10 / RX PC11](https://github.com/bigtreetech/BIGTREETECH-TouchScreenFirmware/blob/3c46b699ca7c265e3ce5c6bf5964f956a6bdb36a/TFT/src/User/Hal/stm32f2_f4xx/uart.c)

The UI reads PA8/PC9 encoder transitions using interrupts and debounces PC8 as the button. Station covers, storage and the full encoder-controlled player interface are not implemented in this hardware test. The touchscreen is intentionally unused and no second encoder is required.

## Connect and test the RS232 header (USART2)

The current display targets use **USART2 on PA3 RX / PA2 TX**, through the five-pin connector marked **RS232**. This replaces the earlier UART4 connection so power and serial can share a cable. The ESP32 UART now uses GPIO13 RX / GPIO14 TX, replacing GPIO16/17. The 115200-baud protocol does not change. Reflash the ESP32 UART target for this pin change. Reflash the display after moving the cable.

Viewed from behind, EXP connectors at the top, RS232 pins run **left to right**:

| Position | BTT RS232 signal | Connection |
| --- | --- | --- |
| 1, leftmost | RST | Leave disconnected |
| 2 | RX2 / PA3 | ESP32 GPIO14, TX |
| 3 | TX2 / PA2 | ESP32 GPIO13, RX |
| 4 | GND | ESP32 / supply GND |
| 5, rightmost | +5V | Regulated 5 V supply |

The serial signals are MCU logic levels, not conventional bipolar RS-232. Do not use an RS-232 level converter or connect 5 V to ESP32 GPIOs. Manufacturer reference: [connector pinout](https://github.com/bigtreetech/BTT-TFT35-E3-V3.0/blob/master/Hardware/BTT%20TFT35-E3%20V3.0PIN.jpg).

The +5V pin connects to the display's power rail. Use one power source for that rail: when supplying through this cable, disconnect the separate BTT POWER feed. If supplying it from the USB-powered ESP32 header, first verify that its 5Vin pin actually supplies voltage (the clone's IN-OUT bridge may be needed), and that the USB source can power both boards and the DAC. With IN-OUT bridged, do not also attach an external 5 V source to that ESP32 header while USB powers it. Common ground is required.

The earlier UART4 bring-up initially selected PA0/PA1 incorrectly. Correcting to PC10 TX / PC11 RX produced passing local loopback and user-confirmed inter-board ping/pong on 22 November 2026. Those results apply to UART4; operation through the newly selected USART2 header still needs confirmation.

Flash the dedicated UART responder to the S3 using its COM/UART USB connector:

```sh
pio run -e s3_uart_poc -t upload --upload-port /dev/cu.YOUR_S3_PORT
pio device monitor -b 115200 --port /dev/cu.YOUR_S3_PORT
```

The link is **115200 baud, 8N1**, full duplex, with newline-delimited JSON. Every two seconds the BTT sends a versioned ping; the S3 returns the sequence number:

```json
{"v":1,"type":"ping","seq":1}
{"v":1,"type":"pong","seq":1}
```

The display changes to `USART2: ESP32 responding` after a valid reply, and back to waiting after six seconds without replies. The S3 USB log prints `UI ping 1 -> pong`, etc. Both test endpoints discard malformed or oversized messages and recover at the next newline. This bring-up protocol uses a 128-byte line buffer and is smaller than the proposed full player protocol.

### UART diagnostics

The current builds include counters so that a missing link can be localized:

- BTT screen: `TX` counts ping packets submitted to its UART, `RX` counts received bytes, `OK` counts valid pong replies, and `BAD` counts rejected/oversized lines. TX should increase every two seconds, even with no S3 connected.
- S3 USB monitor: reports received bytes, lines, pings, pongs, bad lines, and the GPIO13 input level every two seconds, even when no packets arrive. Complete received lines are printed with non-printable bytes escaped.
- Zero S3 received bytes means the code has not received UART input; it is distinct from receiving bytes that fail JSON validation. GPIO13 normally reads high when connected to an idle UART TX. A sustained low level suggests checking pin assignment, ground, or a stuck signal, but it is not a substitute for measurement.
- Valid S3 ping logs with zero BTT RX point toward the return path. Increasing RX with bad frames suggests checking baud/clock accuracy, wiring integrity, and signal levels. Check the counters before changing UART pins or baud rates.

For an S3-only loopback test, disconnect its two UART wires from the BTT, bridge **GPIO14 to GPIO13**, keep the S3 powered through USB, and send `t` followed by Enter in the USB monitor. The S3 sends one ping through UART1, receives it through the jumper, sends a pong, and receives that too. Its log should show a valid ping and pong. Remove the jumper before reconnecting the BTT; never bridge two boards' TX outputs together. Send `?` for counters at any time. This tests the S3 UART path independently; it does not establish BTT transmission or reception.

### Automatic ESP32 loopback build

The dedicated `s3_uart_loopback` environment runs that test automatically every three seconds, without typing commands. Disconnect both UART wires to the BTT and bridge **GPIO14 directly to GPIO13** on the ESP32. Power and monitor the S3 through its COM/UART USB connector:

Before initializing UART, this build also checks the jumper as ordinary GPIO:
GPIO13 uses a weak pull-down and GPIO14 drives low then high twice. Expected
readings are `LOW -> RX=0` and `HIGH -> RX=1`, followed by `[wire] PASS`.
`[wire] FAIL` means the GPIO input did not follow the driven output; check the
jumper, solder joints, pin labels and any other connections before changing UART
configuration. A passing GPIO check with failed UART echoes points toward the
UART initialization or receive path and should be reported with the counters.
This GPIO check runs only in the automatic ESP32 loopback build.

```sh
pio run -e s3_uart_loopback -t upload --upload-port /dev/cu.YOUR_S3_PORT
pio device monitor -b 115200 --port /dev/cu.YOUR_S3_PORT
```

Expected result:

```text
LOOPBACK PASS test 1: GPIO14 TX -> jumper -> GPIO13 RX.
```

A test passes only after both the ping and pong with the current sequence number return in order. It reports `LOOPBACK FAIL` if those echoes have not returned within one second, along with the number of bytes received during the test. Counters accumulate successful and failed probes. Wrong or stale sequence numbers and a standalone pong do not pass the test. A pass verifies the local S3 transmit/receive wiring path, not absolute baud-rate accuracy or BTT operation.

After testing, remove the jumper, restore the three BTT UART wires, and flash `s3_uart_poc` again. Leaving the automatic loopback build installed is not the intended two-board ping-responder test. Restore `s3_pwm_poc` instead when returning to audio playback.

The loopback sequence/timeout verifier has a host test:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -Iinclude \
  tests/uart/test_loopback.cpp -o /tmp/somaplayer-loopback-test
/tmp/somaplayer-loopback-test
```

### Automatic display board loopback build

Use `btt_uart_loopback` to test USART2 entirely on the BTT board, without the ESP32. Disconnect the two UART signal wires to the ESP32, then bridge **RX2 to TX2** on the RS232 connector. Viewed from behind with EXP connectors at the top, these are **pins 2 and 3 from the left**. Do not include RST, GND or +5V in the jumper. Keep the board powered through one 5 V supply connection.

Flash using ST-Link:

```sh
pio run -e btt_uart_loopback -t upload
```

The screen identifies loopback mode and displays `USART2 LOOPBACK: PASS` in green or `USART2 LOOPBACK: FAIL` in red. It runs a new test every three seconds with a one-second timeout. The counters show transmitted tests, received bytes, passes, failures, and bad packets. The same verifier used by the ESP32 loopback requires a matching returned ping followed by its matching pong; merely receiving any bytes or a standalone pong does not pass. Encoder/button readouts and LCD ID remain visible.

This tests the STM32 USART2 transmit/receive path and the connector jumper. It does not establish inter-board wiring or the absolute baud-rate accuracy between the two MCUs, because both local UART directions share the same clock.

Remove the RX2–TX2 jumper before reconnecting the ESP32. Restore the normal display build with `pio run -e btt_ui_poc -t upload` and use `s3_uart_poc` on the ESP32 for the two-board link test.

To test the display without reflashing the audio board, use a 3.3 V USB-UART adapter on RS232 RX2/TX2/GND and return a matching pong line. The standalone PWM and I²S playback firmware targets do not yet answer these messages.

## Validation and follow up

Both targets compiled successfully on 22 November 2026. The BTT build reports 30,604 bytes of flash and 1,708 bytes of static RAM; its initial stack pointer is 0x20020000 and reset handler lies within the 256 KB flash region beginning at 0x08000000. The S3 UART test reports 267,737 bytes of flash and 18,748 bytes of static RAM. The BTT target pins ST STM32 platform 19.7.1, Arduino STM32 2.12.0, Adafruit GFX 1.11.11, BusIO 1.17.4, and ArduinoJson 6.21.5.

Compilation can establish target compatibility, memory usage, and the vector-table address. The user has confirmed LCD startup and both boards' local UART loopback tests. The user also confirmed inter-board ping/pong exchange at 115200 baud with the corrected UART4 mapping. Encoder direction/steps per detent and button state still need testing on this board. No ST-Link upload has been performed by the development tools.

Hardware report on 22 November 2026: the user flashed and connected both boards. The BTT displays the bring-up screen with `waiting for ESP32`; the S3 prints the UART-test banner but no valid ping messages. This confirms display startup and S3 firmware identity. It does not yet establish whether UART bytes are absent or malformed; diagnostic counters were added to distinguish those cases. Encoder/button operation has not been reported.

Subsequent hardware report on 22 November 2026: ESP32 local loopback passes. The display initially received zero bytes in local loopback with PA0/PA1 selected; after correcting UART4 to PC10/PC11, the user confirmed display loopback passes. The user subsequently confirmed the inter-board UART4 ping/pong exchange. The current targets have since moved to USART2 on the RS232 header, pending a new hardware check.

If the backlight turns on but the screen stays blank, report that result and check the LCD ID with the debugger if possible. If the screen works but UART remains waiting, first check crossed TX/RX, common ground, and that `s3_uart_poc` is actually running. An LCD failure does not necessarily indicate a UART or clock failure.

With the two-board ping/pong link now user-confirmed, integrate semantic play/stop/volume commands into the existing S3 playback build, then implement the encoder-only Listening/Tuning views and local station covers. Keep audio output changes separate from initial UI hardware bring-up.

Both display environments compiled successfully after selecting USART2 on 22 November 2026. Hardware validation on the RS232 connector remains pending.

The ESP32 UART test and loopback targets now use GPIO13 RX / GPIO14 TX at the user's request. Prior inter-board confirmation used GPIO16 RX / GPIO17 TX; the new mapping awaits hardware confirmation. The standalone I²S playback and tone builds do not yet implement the UI UART.
