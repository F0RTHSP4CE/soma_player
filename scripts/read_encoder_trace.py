#!/usr/bin/env python3
"""Read the last 256 encoder-edge observations via ST-Link after a physical test."""
import argparse
import datetime
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--json', type=Path, default=ROOT / 'docs/encoder-trace.json')
    args = parser.parse_args()
    nm = ROOT / '.pio-core/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm'
    symbols = subprocess.check_output([str(nm), '-S', str(ROOT / '.pio/build/btt_player/firmware.elf')], text=True)
    match = re.search(r'^([0-9a-fA-F]+)\s+00000820\s+\w\s+encoderTrace$', symbols, re.M)
    if not match:
        raise ValueError('Build/install btt_player with encoder tracing first')
    address = int(match[1], 16)
    if not 0x20000000 <= address <= 0x20020000 - 2080:
        raise ValueError('Invalid trace address')
    controls = re.search(r'^([0-9a-fA-F]+)\s+00000010\s+\w\s+_ZN12_GLOBAL__N_18controlsE$', symbols, re.M)
    if not controls:
        raise ValueError('UI controls snapshot symbol missing')
    controls_address = int(controls[1], 16)
    dropped = re.search(r'^([0-9a-fA-F]+)\s+00000004\s+\w\s+encoderQueueDropped$', symbols, re.M)
    base = [str(ROOT / '.pio-core/packages/tool-openocd/bin/openocd'),
            '-s', str(ROOT / '.pio-core/packages/tool-openocd/openocd/scripts'),
            '-f', 'interface/stlink.cfg', '-c', 'transport select swd',
            '-f', 'target/stm32f2x.cfg', '-c', 'adapter speed 1800']
    with tempfile.TemporaryDirectory(prefix='somaplayer-encoder-') as directory:
        path = Path(directory) / 'trace.bin'
        ui_path = Path(directory) / 'controls.bin'
        drop_path = Path(directory) / 'dropped.bin'
        command = f'init; halt; dump_image {{{path}}} 0x{address:x} 2080; dump_image {{{ui_path}}} 0x{controls_address:x} 16; '
        if dropped:
            command += f'dump_image {{{drop_path}}} 0x{int(dropped[1], 16):x} 4; '
        result = subprocess.run(base + ['-c', command + 'resume; shutdown'],
                                text=True, capture_output=True, timeout=30)
        if result.returncode:
            raise RuntimeError(result.stdout + result.stderr)
        data = path.read_bytes()
        ui_data = ui_path.read_bytes()
        queue_dropped = struct.unpack('<I', drop_path.read_bytes())[0] if dropped else None
    magic, version, count, rest, invalid, positive, negative, applied = struct.unpack('<7Ii', data[:32])
    if magic != 0x53454E43 or version != 1:
        raise ValueError('Wrong running firmware or ELF address')
    events = []
    for number in range(max(0, count - 256), count):
        timestamp, state, detent, changed, _ = struct.unpack_from('<IBbBB', data, 32 + (number % 256) * 8)
        elapsed = None if not events else (timestamp - events[-1]['micros']) & 0xFFFFFFFF
        events.append({'number': number, 'micros': timestamp, 'elapsed_us': elapsed,
                       'state': state, 'changed': changed, 'detent': detent})
        print(f'{number:4} {timestamp:10}us  dt={str(elapsed):>8}  AB={state:02b}  changed={changed:02b}  step={detent:+d}')
    record = {'captured_at': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
              'resting_state': rest, 'total_events': count, 'invalid': invalid,
              'positive': positive, 'negative': negative, 'applied_net': applied, 'events': events}
    candidate, volume, activity = struct.unpack_from('<iiI', ui_data, 4)
    record['ui'] = {'tuning': bool(ui_data[0]), 'candidate': candidate, 'volume': volume, 'last_activity_ms': activity}
    record['queue_dropped'] = queue_dropped
    args.json.write_text(json.dumps(record, indent=2) + '\n')
    print(f'rest={rest:02b}, events={count}, invalid={invalid}, +={positive}, -={negative}, applied={applied}')
    print(f'UI: {record["ui"]}')


if __name__ == '__main__':
    main()
