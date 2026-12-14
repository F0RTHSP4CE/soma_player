#!/usr/bin/env python3
"""Run current host regressions after building s3_player, btt_player and btt_bootloader."""
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    required = [ROOT / '.pio/libdeps/s3_player/ArduinoJson/src/ArduinoJson.h']
    required += [ROOT / f'.pio/build/{target}/firmware.bin'
                 for target in ('btt_player', 'btt_bootloader')]
    if not all(path.is_file() for path in required):
        raise SystemExit('Build s3_player, btt_player and btt_bootloader first.')
    if importlib.util.find_spec('serial') is None:
        raise SystemExit('pyserial is required; run with PlatformIO Python or install pyserial.')

    with tempfile.TemporaryDirectory(prefix='somaplayer-host-tests-') as directory:
        binaries = {}
        sources = sorted((ROOT / 'tests').glob('*/*.cpp'))
        for source in sources:
            binary = Path(directory) / source.stem
            command = ['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                       '-fsanitize=address,undefined', '-pthread', '-Iinclude',
                       '-Isrc/player', '-Isrc/player_ui', '-Itests/audio/support',
                       '-I.pio/libdeps/s3_player/ArduinoJson/src', str(source)]
            if source.stem == 'test_buffering':
                command.append('src/player/BufferedAudioSource.cpp')
            elif source.stem == 'test_equalizer':
                command.append('src/player/RealtimeEqualizer.cpp')
            subprocess.run(command + ['-o', str(binary)], cwd=ROOT, check=True)
            args = [str(binary)]
            if source.stem == 'test_artwork':
                args.append('assets/stations/artwork.bin')
            print(f'Running {source.relative_to(ROOT)}', flush=True)
            subprocess.run(args, cwd=ROOT, check=True)
            binaries[source.stem] = binary
        subprocess.run([sys.executable, 'tests/player/test_display_uploader.py',
                        '--engine', str(binaries['test_firmware_update'])], cwd=ROOT, check=True)
        subprocess.run([sys.executable, 'tests/player/test_artwork_installer.py'], cwd=ROOT, check=True)
    print(f'Passed {len(sources)} C++ suites and both Python suites.', flush=True)


if __name__ == '__main__':
    main()
