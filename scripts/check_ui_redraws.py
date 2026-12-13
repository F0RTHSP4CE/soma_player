#!/usr/bin/env python3
"""Run redraw-isolation checks on the display, then restore normal player firmware."""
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
FIELDS = ['status', 'station', 'message', 'title', 'artist', 'stale', 'footer', 'volume',
          'counter', 'previous', 'candidate', 'next', 'tuning_station', 'tuning_title',
          'tuning_artist', 'tuning_stale', 'description', 'tuning_description', 'previous_2', 'next_2']
CASES = ['unchanged_listening', 'artist_only', 'connecting_status', 'playing_status',
         'volume_partial_bar', 'volume_one_bar', 'volume_emphasis', 'shorter_title',
         'listening_station_change', 'preview_artist_only', 'tuning_selection',
         'unchanged_tuning', 'on_air_change_ignored', 'stale_badge_only']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', required=True, action='store_true')
    parser.add_argument('--json', type=Path, default=ROOT / 'docs/ui-redraw-checks.json')
    args = parser.parse_args()
    check = ROOT / '.pio/build/btt_render_check/firmware.bin'
    player = ROOT / '.pio/build/btt_player/firmware.bin'
    require_direct_image(check); require_direct_image(player)
    nm = ROOT / '.pio-core/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm'
    symbols = subprocess.check_output([str(nm), '-S', str(check.with_suffix('.elf'))], text=True)
    match = re.search(r'^([0-9a-fA-F]+)\s+00000164\s+\w\s+uiRenderCheckResult$', symbols, re.M)
    if not match:
        raise ValueError('Build btt_render_check first; result symbol missing')
    address = int(match[1], 16)
    if not 0x20000000 <= address <= 0x20020000 - 356:
        raise ValueError('Invalid check result address')
    base = [str(ROOT / '.pio-core/packages/tool-openocd/bin/openocd'),
            '-s', str(ROOT / '.pio-core/packages/tool-openocd/openocd/scripts'),
            '-f', 'interface/stlink.cfg', '-c', 'transport select swd',
            '-f', 'target/stm32f2x.cfg', '-c', 'adapter speed 1800']
    log = Path('/tmp/somaplayer-ui-redraw-openocd.log')
    log.write_text('')

    def command(text):
        result = subprocess.run(base + ['-c', text], cwd=ROOT, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        with log.open('a') as stream:
            stream.write(result.stdout)
        if result.returncode:
            raise RuntimeError(result.stdout)
        return result.stdout

    def program(path):
        command(f'program {{{path}}} 0x08000000 verify reset exit')

    target = command('init; halt; flash probe 0; resume; shutdown')
    if not re.search(r'device id = 0x[0-9a-fA-F]*411\b', target) or 'flash size = 256 KiB' not in target:
        raise ValueError('Expected STM32F207VC display')
    backup = Path(f'/tmp/somaplayer-before-ui-fields-{time.time_ns()}.bin')
    command(f'init; halt; dump_image {{{backup}}} 0x08000000 262144; resume; shutdown')
    attempted, passed = False, False
    with tempfile.TemporaryDirectory(prefix='somaplayer-redraw-') as directory:
        dump = Path(directory) / 'results.bin'
        try:
            attempted = True
            print('Running display redraw checks...', flush=True)
            program(check)
            for _ in range(15):
                time.sleep(1)
                command(f'init; halt; dump_image {{{dump}}} 0x{address:x} 356; resume; shutdown')
                values = struct.unpack('<89I', dump.read_bytes())
                if values[0] == 0x53555243 and values[2] in (2, 3):
                    break
            if values[:5] != (0x53555243, 1, 2, 14, 0):
                raise ValueError(f'Redraw checks failed or incomplete: {values[:5]}')
            cases = []
            for index, name in enumerate(CASES):
                mask, blits, layouts, covers, bars, pixels = values[5 + index * 6:11 + index * 6]
                cases.append({'name': name, 'changed_fields': [name for i, name in enumerate(FIELDS) if mask & (1 << i)],
                              'field_blits': blits, 'full_layout_redraws': layouts,
                              'cover_redraws': covers, 'bar_redraws': bars, 'field_pixels': pixels})
            passed = True
        finally:
            if attempted:
                print('Restoring normal display player...', flush=True)
                program(player if passed else backup)
    result = {'captured_at': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
              'passed': True, 'cases': cases,
              'scope': 'On-device rendering counters; human visual flicker assessment remains separate',
              'firmware_sha256': hashlib.sha256(player.read_bytes()).hexdigest(),
              'backup': str(backup), 'restored_target': 'btt_player'}
    args.json.write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result, indent=2), flush=True)


if __name__ == '__main__':
    main()
