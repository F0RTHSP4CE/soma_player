#!/usr/bin/env python3
"""Run the display benchmark through ST-Link, read DWT results, restore player.

Build btt_display_bench, btt_player and btt_player_gpio first. Hardware writes only
occur with --run; --dump decodes an existing 240-byte result without hardware.
"""
import argparse
import datetime
import hashlib
import json
import re
import struct
import subprocess
import tempfile
import time
from pathlib import Path
from zoneinfo import ZoneInfo
from display_firmware import require_direct_image

ROOT = Path(__file__).resolve().parents[1]
NAMES = ['screen_fill', 'cover_128', 'cover_64', 'text', 'listening_full',
         'tuning_full', 'tuning_selection', 'volume']

def decode(data):
    if len(data) != 240:
        raise ValueError('Expected 240-byte result structure')
    values = struct.unpack('<60I', data)
    magic, version, status, stage, clock, repeats, elapsed, flags = values[:8]
    if magic != 0x53504442 or version != 1:
        raise ValueError('Invalid benchmark signature/version')
    if status != 2:
        raise ValueError(f'Benchmark not complete: status={status}, stage={stage}')
    if not clock or not repeats:
        raise ValueError('Invalid clock/repetition count')
    result = {'captured_at': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
              'clock_hz': clock, 'repetitions': repeats, 'elapsed_ms': elapsed,
              'timing_source': 'Cortex-M3 DWT CYCCNT; nominal HCLK conversion', 'backends': {}}
    result['fsmc_batched_text'] = bool(flags & 1)
    offset = 8
    for backend in ['gpio', 'fsmc']:
        panel, ready = values[offset:offset+2]; offset += 2
        if not ready or panel in (0, 0xFFFF):
            raise ValueError(f'{backend}: missing/invalid LCD identification 0x{panel:04x}')
        metrics = {}
        for name in NAMES:
            low, high, total = values[offset:offset+3]; offset += 3
            if not low or high < low or total < low * repeats:
                raise ValueError(f'Invalid cycle counts for {backend}/{name}')
            scale = 1e6 / clock
            metrics[name] = {'min_us': low * scale, 'max_us': high * scale,
                             'mean_us': total * scale / repeats,
                             'min_cycles': low, 'max_cycles': high, 'total_cycles': total}
        result['backends'][backend] = {'panel_id': panel, 'metrics': metrics}
    if result['backends']['gpio']['panel_id'] != result['backends']['fsmc']['panel_id']:
        raise ValueError('GPIO/FSMC LCD IDs disagree; do not assume bus initialization succeeded')
    return result

def print_result(result):
    print(f"HCLK={result['clock_hz']} Hz, {result['repetitions']} timed trials, "
          f"LCD=0x{result['backends']['fsmc']['panel_id']:04x}")
    print(f"{'Operation':20s} {'GPIO mean us':>14s} {'FSMC mean us':>14s} {'Speedup':>9s}")
    for name in NAMES:
        gpio = result['backends']['gpio']['metrics'][name]['mean_us']
        fsmc = result['backends']['fsmc']['metrics'][name]['mean_us']
        print(f'{name:20s} {gpio:14.2f} {fsmc:14.2f} {gpio/fsmc:8.2f}x')

def run_hardware():
    executable = ROOT / '.pio-core/packages/tool-openocd/bin/openocd'
    scripts = ROOT / '.pio-core/packages/tool-openocd/openocd/scripts'
    nm = ROOT / '.pio-core/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm'
    bench = ROOT / '.pio/build/btt_display_bench/firmware.bin'
    elf = bench.with_suffix('.elf')
    player = ROOT / '.pio/build/btt_player/firmware.bin'
    fallback = ROOT / '.pio/build/btt_player_gpio/firmware.bin'
    for image in (bench, player, fallback): require_direct_image(image)
    for path in [executable, nm, bench, elf, player, fallback]:
        if not path.is_file(): raise ValueError(f'Missing required build/tool: {path}')
    symbols = subprocess.run([str(nm), '-S', str(elf)], check=True, text=True,
                             capture_output=True).stdout
    match = re.search(r'^([0-9a-fA-F]+)\s+([0-9a-fA-F]+)\s+\w\s+displayBenchResults$', symbols, re.M)
    if not match or int(match[2], 16) != 240:
        raise ValueError('Benchmark result symbol missing or has incorrect size')
    address = int(match[1], 16)
    if not 0x20000000 <= address < 0x20020000 - 240:
        raise ValueError('Result address is not within STM32F207 system RAM')
    base = [str(executable), '-s', str(scripts), '-f', 'interface/stlink.cfg',
            '-c', 'transport select swd', '-f', 'target/stm32f2x.cfg',
            '-c', 'adapter speed 1800']
    logs = []
    def command(text):
        process = subprocess.run(base + ['-c', text], cwd=ROOT, text=True,
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        logs.append(process.stdout)
        Path('/tmp/somaplayer-display-openocd.log').write_text('\n'.join(logs))
        if process.returncode:
            raise RuntimeError(process.stdout)
        return process.stdout
    def program(path):
        command(f'program {{{path}}} 0x08000000 verify reset exit')
    # Fail closed on another STM32 family or larger/different display variant.
    probe = command('init; reset halt; flash probe 0; resume; shutdown')
    if not re.search(r'device id = 0x[0-9a-fA-F]*411\b', probe) or 'flash size = 256 KiB' not in probe:
        raise ValueError('Connected target is not the expected 256 KiB STM32F207 device')
    restored_binary = fallback
    attempted_flash = False
    with tempfile.TemporaryDirectory(prefix='somaplayer-bench-') as directory:
        dump = Path(directory) / 'results.bin'
        try:
            attempted_flash = True
            print('Flashing display benchmark...', flush=True)
            program(bench)
            print('Running GPIO and FSMC workloads on the target...', flush=True)
            time.sleep(5)
            raw = None
            for _ in range(12):
                command(f'init; halt; dump_image {{{dump}}} 0x{address:08x} 240; resume; shutdown')
                raw = dump.read_bytes()
                if len(raw) == 240:
                    header = struct.unpack('<8I', raw[:32])
                    if header[0] == 0x53504442 and header[2] == 2: break
                    if header[0] == 0x53504442 and header[2] == 3:
                        raise RuntimeError(f'Firmware benchmark failed at stage {header[3]}')
                time.sleep(1)
            result = decode(raw or b'')
            restored_binary = player
            result['target_device_id'] = re.search(r'device id = (0x[0-9a-fA-F]+)', probe)[1]
            result['benchmark_firmware_sha256'] = hashlib.sha256(bench.read_bytes()).hexdigest()
            result['restored_firmware_sha256'] = hashlib.sha256(player.read_bytes()).hexdigest()
            result['restored_target'] = 'btt_player'
            return result, raw
        finally:
            if attempted_flash:
                print(f'Restoring {restored_binary.parent.name}...', flush=True)
                program(restored_binary)
                print('Player firmware restored and running.', flush=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--run', action='store_true', help='flash and measure the connected display')
    group.add_argument('--dump', type=Path, help='decode an existing RAM dump without hardware')
    parser.add_argument('--json', type=Path, help='save decoded results')
    parser.add_argument('--raw', type=Path, help='save raw results for audit/re-decoding')
    args = parser.parse_args()
    if args.run: result, raw = run_hardware()
    else: raw = args.dump.read_bytes(); result = decode(raw)
    print_result(result)
    if args.json: args.json.write_text(json.dumps(result, indent=2) + '\n')
    if args.raw: args.raw.write_bytes(raw)

if __name__ == '__main__': main()
