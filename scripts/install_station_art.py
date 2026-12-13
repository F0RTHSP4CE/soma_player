#!/usr/bin/env python3
"""Install/verify the artwork pack over ST-Link using a temporary SPI flash loader.

Build btt_art_installer first. Backs up MCU firmware and the affected SPI region
to /tmp, erases only that SPI region, verifies every byte, and restores the exact
MCU backup, including its resident bootloader, on success or failure.
"""
import argparse
from contextlib import contextmanager
import datetime
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import time
import zlib
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[1]
CHUNK = 32768


def validate_pack(data, manifest):
    magic, version, count, width, height, length, crc, catalog = struct.unpack('<8s6I32s', data[:64])
    expected_catalog = hashlib.sha256(('\n'.join(s['id'] for s in manifest['stations']) + '\n').encode()).digest()
    if (magic, version, count, width, height, length) != (b'SOMAART1', 1, 51, 128, 128, 51 * 32768):
        raise ValueError('Invalid artwork header')
    if catalog != expected_catalog or len(data) != 4096 + length or len(data) > 8 * 1024 * 1024:
        raise ValueError('Artwork catalog/length mismatch')
    if zlib.crc32(data[4096:]) != crc:
        raise ValueError('Artwork payload CRC mismatch')
    for index in range(count):
        expected = struct.unpack_from('<I', data, 64 + index * 4)[0]
        if zlib.crc32(data[4096 + index * CHUNK:4096 + (index + 1) * CHUNK]) != expected:
            raise ValueError(f'Artwork CRC mismatch at station {index}')


@contextmanager
def temporary_installer(program, installer, backup):
    """Restore every MCU flash sector, including the loader, after temporary use."""
    if backup.stat().st_size != 262144:
        raise ValueError('Incomplete MCU backup; refusing to replace firmware')
    try:
        program(installer)
        yield
    finally:
        print('Restoring original MCU firmware and bootloader...', flush=True)
        program(backup)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', action='store_true', required=True, help='write the connected display external flash')
    parser.add_argument('--json', type=Path, default=Path('/tmp/somaplayer-artwork-install-results.json'))
    args = parser.parse_args()
    data = (ROOT / 'assets/stations/artwork.bin').read_bytes()
    validate_pack(data, json.loads((ROOT / 'assets/stations/manifest.json').read_text()))
    pack_meta = json.loads((ROOT / 'assets/stations/artwork.json').read_text())
    sha = hashlib.sha256(data).hexdigest()
    if sha != pack_meta['sha256']:
        raise ValueError('Pack SHA256 mismatch')
    installer = ROOT / '.pio/build/btt_art_installer/firmware.bin'
    nm = ROOT / '.pio-core/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm'
    symbols = subprocess.check_output([str(nm), '-S', str(installer.with_suffix('.elf'))], text=True)
    match = re.search(r'^([0-9a-fA-F]+)\s+00008020\s+\w\s+artworkMailbox$', symbols, re.M)
    if not match:
        raise ValueError('Installer mailbox missing/incorrect size')
    address = int(match[1], 16)
    if not 0x20000000 <= address <= 0x20020000 - 32800:
        raise ValueError('Invalid mailbox address')
    if not installer.is_file():
        raise ValueError(f'Missing firmware: {installer}')
    base = [str(ROOT / '.pio-core/packages/tool-openocd/bin/openocd'),
            '-s', str(ROOT / '.pio-core/packages/tool-openocd/openocd/scripts'),
            '-f', 'interface/stlink.cfg', '-c', 'transport select swd',
            '-f', 'target/stm32f2x.cfg', '-c', 'adapter speed 1800']
    log = Path('/tmp/somaplayer-artwork-install-openocd.log')
    log.write_text('')

    def command(text):
        process = subprocess.run(base + ['-c', text], cwd=ROOT, text=True,
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=40)
        with log.open('a') as stream:
            stream.write(process.stdout)
        if process.returncode:
            raise RuntimeError(process.stdout)
        return process.stdout

    def program(path):
        command(f'program {{{path}}} 0x08000000 verify reset exit')

    probe = command('init; halt; flash probe 0; resume; shutdown')
    if not re.search(r'device id = 0x[0-9a-fA-F]*411\b', probe) or 'flash size = 256 KiB' not in probe:
        raise ValueError('Expected STM32F207VC display')
    previous = Path(f'/tmp/somaplayer-pre-artwork-mcu-{time.time_ns()}.bin')
    command(f'init; halt; dump_image {{{previous}}} 0x08000000 262144; resume; shutdown')
    print(f'MCU firmware backup: {previous}', flush=True)
    backup = Path(f'/tmp/somaplayer-pre-artwork-spi-{time.time_ns()}.bin')
    with tempfile.TemporaryDirectory(prefix='somaplayer-art-') as directory:
        temporary = Path(directory)
        header_path, request_path, payload_path = [temporary / name for name in ('header.bin', 'request.bin', 'data.bin')]

        def header():
            command(f'init; halt; dump_image {{{header_path}}} 0x{address:x} 32; resume; shutdown')
            values = struct.unpack('<8I', header_path.read_bytes())
            if values[0] != 0x53414D42 or values[1] != 1:
                raise ValueError('Invalid installer mailbox')
            return values

        def execute(op, offset, length, payload=None):
            crc = zlib.crc32(payload) if payload is not None else 0
            request_path.write_bytes(struct.pack('<4I', 0, offset, length, crc))
            actions = f'init; halt; load_image {{{request_path}}} 0x{address + 12:x} bin; '
            if payload is not None:
                payload_path.write_bytes(payload)
                actions += f'load_image {{{payload_path}}} 0x{address + 32:x} bin; '
            actions += f'mww 0x{address + 8:x} {op}; resume; shutdown'
            command(actions)
            deadline = time.monotonic() + 30
            while True:
                result = header()
                if result[3] == 2 and result[2] == 0:
                    break
                if result[3] == 3 or time.monotonic() >= deadline:
                    raise RuntimeError(f'Flash command {op} failed/timed out at 0x{offset:x}: {result}')
                time.sleep(0.05)
            if op == 1:
                command(f'init; halt; dump_image {{{payload_path}}} 0x{address + 32:x} {length}; resume; shutdown')
                output = payload_path.read_bytes()
                if len(output) != length or zlib.crc32(output) != result[6]:
                    raise ValueError('SWD readback CRC mismatch')
                return output

        with temporary_installer(program, installer, previous):
            time.sleep(0.1)
            identification = header()[7]
            if identification != 0x684017:
                raise ValueError(f'Expected identified BoyaMicro chip, got 0x{identification:06X}')
            print(f'Backing up {len(data):,} bytes of external flash...', flush=True)
            with backup.open('wb') as stream:
                for offset in range(0, len(data), CHUNK):
                    stream.write(execute(1, offset, min(CHUNK, len(data) - offset)))
            print(f'External flash backup: {backup}', flush=True)
            print('Erasing artwork region (remaining external flash preserved)...', flush=True)
            for offset in range(0, len(data), 65536):
                execute(2, offset, min(65536, len(data) - offset))
            print('Writing 51 covers; catalog header is committed last...', flush=True)
            for offset in range(4096, len(data), CHUNK):
                payload = data[offset:offset + CHUNK]
                execute(3, offset, len(payload), payload)
                if (offset - 4096) // CHUNK % 10 == 0:
                    print(f'  cover {(offset - 4096) // CHUNK + 1}/51', flush=True)
            execute(3, 0, 4096, data[:4096])
            print('Reading back and comparing every byte...', flush=True)
            readback = bytearray()
            for offset in range(0, len(data), CHUNK):
                output = execute(1, offset, min(CHUNK, len(data) - offset))
                if output != data[offset:offset + len(output)]:
                    raise ValueError(f'External flash readback mismatch at 0x{offset:x}')
                readback.extend(output)
            readback_sha = hashlib.sha256(readback).hexdigest()
            if readback_sha != sha:
                raise ValueError('Installed SHA256 mismatch')
        result = {'captured_at': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
                  'jedec_id': f'0x{identification:06X}', 'stations': 51,
                  'written_bytes': len(data), 'region_start': 0, 'region_end_exclusive': len(data),
                  'pack_sha256': sha, 'readback_sha256': readback_sha,
                  'verification': 'full byte comparison and SHA256',
                  'mcu_backup': str(previous), 'spi_region_backup': str(backup),
                  'restored_target': 'original MCU image (including bootloader)',
                  'restored_firmware_sha256': hashlib.sha256(previous.read_bytes()).hexdigest()}
        args.json.write_text(json.dumps(result, indent=2) + '\n')
        print(json.dumps(result, indent=2), flush=True)


if __name__ == '__main__':
    main()
