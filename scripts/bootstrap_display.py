#!/usr/bin/env python3
"""Prepare or install bootloader + relocated application in one ST-Link session."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
from display_firmware import combine

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--app', type=Path, required=True)
    parser.add_argument('--prepare-only', action='store_true')
    args = parser.parse_args()
    subprocess.run([sys.executable, '-m', 'platformio', 'run', '-e', 'btt_bootloader'], cwd=ROOT, check=True)
    boot = ROOT / '.pio/build/btt_bootloader/firmware.bin'
    combined = args.app.resolve().with_name('firmware-bootstrap.bin')
    combined.write_bytes(combine(boot.read_bytes(), args.app.read_bytes()))
    print(f'Combined initial installation image: {combined}', flush=True)
    if args.prepare_only:
        return
    openocd = ROOT / '.pio-core/packages/tool-openocd'
    backup = Path(tempfile.mkdtemp(prefix='somaplayer-before-bootloader-')) / 'display-flash.bin'
    # Guard the exact F207VC flash size before erasing, and retain a raw backup.
    commands = [
        'adapter speed 1800', 'init', 'reset halt',
        'if {([mrw 0xE0042000] & 0xfff) != 0x411} {error "Not STM32F207"}',
        'if {([mrw 0x1FFF7A20] >> 16) != 256} {error "Not a 256 KiB STM32F207VC"}',
        f'dump_image {{{backup}}} 0x08000000 262144',
        f'program {{{combined}}} 0x08000000 verify reset', 'shutdown',
    ]
    command = [str(openocd / 'bin/openocd'), '-s', str(openocd / 'openocd/scripts'),
               '-f', 'interface/stlink.cfg', '-c', 'transport select swd', '-f', 'target/stm32f2x.cfg']
    for item in commands:
        command.extend(['-c', item])
    print(f'Original display flash backup: {backup}', flush=True)
    subprocess.run(command, cwd=ROOT, check=True)


if __name__ == '__main__':
    main()
