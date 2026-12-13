#!/usr/bin/env python3
"""Read LED/DMA and UART-link state through ST-Link, without flashing or resetting.

The installed btt_player must match its local ELF. This checks controller state;
LED appearance and actual pulse edges require visual/scope inspection separately.
"""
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

ROOT = Path(__file__).resolve().parents[1]


def main():
    binary = ROOT / '.pio/build/btt_player/firmware.bin'
    nm = ROOT / '.pio-core/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm'
    symbols = subprocess.check_output([str(nm), '-S', str(binary.with_suffix('.elf'))], text=True)

    def symbol(name):
        match = re.search(r'^([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+\w\s+' + re.escape(name) + '$', symbols, re.M)
        if not match:
            raise ValueError(f'Missing firmware symbol: {name}')
        return int(match[1], 16)

    led = symbol('knobLedStatus')
    last_state = symbol('_ZN12_GLOBAL__N_19lastStateE')
    connected = symbol('_ZN12_GLOBAL__N_19connectedE')
    base = [str(ROOT / '.pio-core/packages/tool-openocd/bin/openocd'),
            '-s', str(ROOT / '.pio-core/packages/tool-openocd/openocd/scripts'),
            '-f', 'interface/stlink.cfg', '-c', 'transport select swd',
            '-f', 'target/stm32f2x.cfg', '-c', 'adapter speed 1800']
    samples = []
    with tempfile.TemporaryDirectory(prefix='somaplayer-leds-') as directory:
        directory = Path(directory)
        for index in range(2):
            if index:
                time.sleep(2)
            ranges = {'led': (led, 56), 'last_state': (last_state, 4), 'connected': (connected, 1),
                      'timer': (0x40000400, 64), 'dma': (0x40026040, 24),
                      'gpio_mode': (0x40020800, 4), 'gpio_af': (0x40020820, 4)}
            command = 'init; halt; '
            for name, (address, length) in ranges.items():
                command += f'dump_image {{{directory / name}}} 0x{address:x} {length}; '
            command += 'resume; shutdown'
            process = subprocess.run(base + ['-c', command], cwd=ROOT, text=True, capture_output=True, timeout=30)
            if process.returncode:
                raise RuntimeError(process.stdout + process.stderr)
            values = struct.unpack('<14I', (directory / 'led').read_bytes())
            if values[0] != 0x534C4544:
                raise ValueError('Wrong running firmware/result address')
            sample = dict(zip(['ready', 'frames', 'completed', 'errors', 'timer_hz', 'period_ticks', 'rgb', 'last_frame_ms'], values[1:9]))
            sample['mode'] = ['station', 'buffering', 'tuning', 'volume'][values[9]]
            sample['pixels'] = [f'0x{rgb:06x}' for rgb in values[10:14]]
            assert all(all((rgb >> shift) & 255 <= 48 for shift in (0, 8, 16)) for rgb in values[10:14])
            sample['last_state_ms'] = struct.unpack('<I', (directory / 'last_state').read_bytes())[0]
            sample['player_link_connected'] = bool((directory / 'connected').read_bytes()[0])
            samples.append(sample)
        timer = struct.unpack('<16I', (directory / 'timer').read_bytes())
        dma = struct.unpack('<6I', (directory / 'dma').read_bytes())
        mode = struct.unpack('<I', (directory / 'gpio_mode').read_bytes())[0]
        af = struct.unpack('<I', (directory / 'gpio_af').read_bytes())[0]
    for sample in samples:
        assert sample['ready'] and not sample['errors'], sample
        assert sample['completed'] >= sample['frames'] - 1, sample
        assert sample['timer_hz'] == 60000000 and sample['period_ticks'] == 75, sample
        assert sample['player_link_connected'], sample
    # Identical/dark monochrome artwork may legitimately produce a steady glow.
    assert samples[1]['frames'] >= samples[0]['frames'] > 0, samples
    assert samples[1]['last_state_ms'] != samples[0]['last_state_ms'], samples
    assert timer[0] & 1 and timer[3] & 0x100 and timer[10] == 0 and timer[11] == 74, timer
    assert (dma[0] >> 25) & 7 == 5 and dma[2] == 0x40000438, dma
    assert (mode >> 14) & 3 == 2 and (af >> 28) & 15 == 2
    result = {'captured_at': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
              'passed': True, 'firmware_sha256': hashlib.sha256(binary.read_bytes()).hexdigest(),
              'samples': samples, 'pin': 'PC7 / TIM3_CH2 AF2',
              'dma': 'DMA1 stream 2 channel 5, TIM3 update request',
              'scope': 'Timer/DMA registers, bounded per-LED output, zero DMA errors and continuing UART updates; a station theme may be steady; not visual/scope verification'}
    Path('/tmp/somaplayer-knob-led-runtime.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
