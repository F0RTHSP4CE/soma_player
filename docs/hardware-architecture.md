# Hardware and wiring

The ESP32-S3 N16R8 handles Wi-Fi, MP3 decoding, I²S audio, metadata and saved
settings. The BIGTREETECH TFT35-E3 V3.0 (STM32F207VC, 256 KiB flash / 128 KiB RAM)
handles the 480×320 display, existing push encoder, four RGB LEDs and local covers.
The PCM5102A supplies stereo line output to an external amplifier or powered
speakers. The touchscreen is unused.

## Display UART and power

ESP32 UART1 uses GPIO13 RX / GPIO14 TX. The display uses USART2, PA3 RX / PA2 TX,
at 115200 baud, 8N1, with the [player protocol](integrated-player.md#uart-contract).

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

## PCM5102A DAC


Power off before wiring. These numbers are GPIO labels on the ESP32-S3 N16R8 header, not physical header positions.

| PCM5102A module signal | ESP32-S3 connection |
| --- | --- |
| BCK / BCLK | GPIO5 |
| LCK / LRCK / WS | GPIO6 |
| DIN | GPIO7 |
| GND | GND |
| SCK / MCLK | GND; no ESP32 connection |

Keep GPIO13/14 reserved for the display UART (RX13 / TX14); these replace the earlier confirmed GPIO16/17 assignment. GPIO4 is unused.

Configure the DAC for I²S: FMT low, XSMT high (3.3 V, unmuted), DEMP low, and FLT low for normal latency, unless the module already supplies these straps. Do not override an existing hardwired strap with the opposite supply. SCK is held low for the DAC's internal BCK-derived PLL; firmware does not route MCLK to a GPIO. See the [TI PCM5102A datasheet](https://www.ti.com/lit/ds/symlink/pcm5102a.pdf).

Module power is board-specific: use 5 V on VIN only if the module supports it through an onboard regulator; a 3.3 V supply input requires 3.3 V. Never apply 5 V to DAC logic pins. Connect L/R/GND analog outputs to the amplifier's line inputs; these outputs do not directly drive a passive speaker. The PWM RC filter is not used. Start with amplifier volume low.

## ST-Link wiring and power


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

Use `btt_bootstrap` for initial installation or bootloader recovery; routine
application updates use ESP32 USB. See [display updates](display-updates.md).
The display uses the STM32 internal-HSI PLL at 120 MHz.

## Board reference

- [ESP32-S3 schematic and board identification](hardware/yd-esp32-s3/README.md)
