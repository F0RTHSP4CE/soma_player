#!/usr/bin/env python3
"""Read the onboard flash probe through ST-Link; --run installs normal btt_player.

Build btt_player first. No command writes or erases the external SPI flash.
--read requires the running firmware to match the local btt_player ELF.
"""
import argparse
import datetime
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import time
from zoneinfo import ZoneInfo
from display_firmware import require_direct_image

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--run', action='store_true', help='install normal player firmware, then inspect')
    mode.add_argument('--read', action='store_true', help='inspect already-installed matching firmware')
    parser.add_argument('--json', type=Path, help='save the result')
    args = parser.parse_args()
    binary = ROOT / '.pio/build/btt_player/firmware.bin'
    if args.run: require_direct_image(binary)
    elf = binary.with_suffix('.elf')
    nm = ROOT / '.pio-core/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm'
    symbols = subprocess.check_output([str(nm), '-S', str(elf)], text=True)
    match = re.search(r'^([0-9a-fA-F]+)\s+00000020\s+\w\s+externalFlashProbeResult$', symbols, re.M)
    if not match:
        raise ValueError('Build btt_player with the external flash probe first')
    address = int(match[1], 16)
    if not 0x20000000 <= address <= 0x20020000 - 32:
        raise ValueError('Invalid result address')
    base = [str(ROOT / '.pio-core/packages/tool-openocd/bin/openocd'),
            '-s', str(ROOT / '.pio-core/packages/tool-openocd/openocd/scripts'),
            '-f', 'interface/stlink.cfg', '-c', 'transport select swd',
            '-f', 'target/stm32f2x.cfg', '-c', 'adapter speed 1800']
    logs = []

    def command(text):
        process = subprocess.run(base + ['-c', text], cwd=ROOT, text=True,
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        logs.append(process.stdout)
        Path('/tmp/somaplayer-flash-probe-openocd.log').write_text('\n'.join(logs))
        if process.returncode:
            raise RuntimeError(process.stdout)
        return process.stdout

    probe = command('init; halt; flash probe 0; resume; shutdown')
    if not re.search(r'device id = 0x[0-9a-fA-F]*411\b', probe) or 'flash size = 256 KiB' not in probe:
        raise ValueError('Connected target is not the expected STM32F207VC')
    if args.run:
        backup = Path('/tmp/somaplayer-before-flash-probe.bin')
        if backup.exists():
            backup = Path(f'/tmp/somaplayer-before-flash-probe-{time.time_ns()}.bin')
        command(f'init; halt; dump_image {{{backup}}} 0x08000000 262144; resume; shutdown')
        print(f'Previous MCU firmware saved to {backup}', flush=True)
        command(f'program {{{binary}}} 0x08000000 verify reset exit')
        time.sleep(1)
    with tempfile.TemporaryDirectory(prefix='somaplayer-flash-probe-') as directory:
        dump = Path(directory) / 'probe.bin'
        command(f'init; halt; dump_image {{{dump}}} 0x{address:08x} 32; resume; shutdown')
        magic, version, status, first, second, third, capacity, register = struct.unpack('<8I', dump.read_bytes())
    if magic != 0x5350464C or version != 1 or status == 0:
        raise ValueError('No completed probe at the expected address; check running firmware/ELF match')
    manufacturer = {0xEF: 'Winbond', 0x68: 'BoyaMicro', 0xC8: 'GigaDevice', 0xC2: 'Macronix'}.get(first >> 16, 'Unknown')
    result = {
        'captured_at': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
        'target_device_id': re.search(r'device id = (0x[0-9a-fA-F]+)', probe)[1],
        'firmware_sha256': hashlib.sha256(binary.read_bytes()).hexdigest(),
        'status': {1: 'valid', 2: 'no_response', 3: 'inconsistent_id', 4: 'unknown_density'}.get(status, 'unknown'),
        'jedec_ids': [f'0x{value:06X}' for value in (first, second, third)],
        'manufacturer': manufacturer, 'capacity_bytes': capacity,
        'capacity_source': 'JEDEC density byte; no destructive capacity test',
        'status_register': f'0x{register:02X}',
        'spi': {'peripheral': 'SPI3', 'mosi': 'PB5', 'miso': 'PB4', 'sck': 'PB3', 'cs': 'PB6', 'probe_hz': 1000000},
        'external_flash_modified': False,
    }
    print(json.dumps(result, indent=2))
    if args.json:
        args.json.write_text(json.dumps(result, indent=2) + '\n')
    if status != 1:
        raise SystemExit('Flash identification failed; player firmware remains running.')


if __name__ == '__main__':
    main()
