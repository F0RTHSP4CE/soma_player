#!/usr/bin/env python3
"""Replay the display firmware's menu on the host and capture its 480x320 frames."""

from pathlib import Path
import subprocess
import tempfile

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SUPPORT = ROOT / 'scripts/host_ui'
LIBS = ROOT / '.pio/libdeps/btt_player'
OUTPUT = ROOT / 'artifacts/additional-menu'


def main():
    gfx = LIBS / 'Adafruit GFX Library'
    json = LIBS / 'ArduinoJson/src'
    if not (gfx / 'Adafruit_GFX.cpp').is_file() or not (json / 'ArduinoJson.h').is_file():
        raise SystemExit('Build btt_player first to install the display libraries.')

    with tempfile.TemporaryDirectory(prefix='somaplayer-menu-demo-') as directory:
        work = Path(directory)
        # Core GFX uses Print and pgmspace; its I2C/SPI backends are unused here.
        for header in ['Print.h', 'HardwareSerial.h']:
            (work / header).write_text('#include "Arduino.h"\n')
        for header in ['Adafruit_I2CDevice.h', 'Adafruit_SPIDevice.h']:
            (work / header).write_text('#pragma once\n')
        (work / 'pgmspace.h').write_text('#define PROGMEM\n')

        includes = [SUPPORT, work, gfx, json, ROOT / 'include', ROOT / 'src/ui', ROOT / 'src/player_ui']
        firmware = [ROOT / 'src/player_ui' / name for name in
                    ['main.cpp', 'AdditionalMenu.cpp', 'UiFields.cpp', 'UiTypography.cpp']]
        binary = work / 'demo'
        subprocess.run([
            'c++', '-std=c++17', '-O2', '-DARDUINO=10819',
            '-DARDUINOJSON_ENABLE_ARDUINO_STRING=0', '-DARDUINOJSON_ENABLE_ARDUINO_STREAM=0',
            '-DARDUINOJSON_ENABLE_ARDUINO_PRINT=0', '-DARDUINOJSON_ENABLE_PROGMEM=0',
            '-DSOMAPLAYER_ENCODER_DIRECTION=-1', '-DSOMAPLAYER_ENCODER_DETENT_STATE=3',
            *[f'-I{path}' for path in includes], *firmware,
            SUPPORT / 'additional_menu_demo.cpp', gfx / 'Adafruit_GFX.cpp', '-o', binary,
        ], check=True)
        subprocess.run([binary, ROOT / 'assets/stations/artwork.bin'], cwd=work, check=True)
        OUTPUT.mkdir(parents=True, exist_ok=True)
        for name in ['menu-open', 'menu-scrolled', 'menu-countdown', 'menu-dismissed',
                     'equalizer-edit', 'eq-on', 'lighting', 'about']:
            path = OUTPUT / f'{name}.png'
            with Image.open(work / f'{name}.ppm') as image:
                image.save(path)
            print(path)


if __name__ == '__main__':
    main()
