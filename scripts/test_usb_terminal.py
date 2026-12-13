#!/usr/bin/env python3
"""Check diagnostic timing and terminal entry/exit without changing Wi-Fi settings."""
import argparse
import hashlib
import json
from pathlib import Path
import time

import serial

ROOT = Path(__file__).resolve().parents[1]
HINT = b'Press enter to enter terminal\r\n'
ENTRY = b'Type help for commands list\r\nsoma> '


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', required=True)
    args = parser.parse_args()
    port = serial.Serial()
    port.port = args.port
    port.baudrate = 115200
    port.timeout = 0.1
    port.dtr = port.rts = False
    transcript = bytearray()
    partial = bytearray()
    stats = []

    def read():
        data = port.read(port.in_waiting or 1)
        transcript.extend(data)
        partial.extend(data)
        while b'\n' in partial:
            line, _, rest = partial.partition(b'\n')
            partial[:] = rest
            if line.startswith(b'[player] ') and b' frames=' in line:
                stats.append(time.monotonic())

    def collect(seconds):
        start = len(transcript)
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            read()
        return bytes(transcript[start:])

    def send(command, needle, timeout=5):
        start = len(transcript)
        port.write(command)
        port.flush()
        deadline = time.monotonic() + timeout
        while needle not in transcript[start:]:
            assert time.monotonic() < deadline, 'Console timeout; see /tmp/somaplayer-terminal-test.bin'
            read()
        return bytes(transcript[start:])

    port.open()
    try:
        deadline = time.monotonic() + 45
        while len(stats) < 3:
            assert time.monotonic() < deadline, 'No periodic playback statistics'
            read()
        collect(0.2)
        intervals = [round(b - a, 3) for a, b in zip(stats, stats[1:])]
        assert all(2.7 <= interval <= 3.4 for interval in intervals), intervals
        raw = bytes(transcript)
        lines = raw.split(b'\r\n')
        for i, line in enumerate(lines[:-1]):
            if line.startswith(b'['):
                assert lines[i + 1] == HINT.strip(), 'Missing diagnostic entry hint'

        for ending in (b'\r\n', b'\n', b'\r'):
            entered = send(ending, ENTRY)
            assert entered.count(ENTRY) == 1
            help_output = send(b'help\r\n', b'soma> ')
            assert b'Commands: wifi,' in help_output and b'help, exit' in help_output
            status = send(b'status\r\n', b'soma> ')
            assert b'Wi-Fi: connected;' in status
            assert collect(7) == b'', 'Diagnostics appeared while terminal active'
            exited = send(b'exit' + ending, HINT)
            assert b'Diagnostics resumed.' in exited and b'soma> ' not in exited
            resumed = collect(4)
            assert b'[player] ' in resumed and HINT in resumed
            assert ENTRY not in resumed, 'CRLF incorrectly re-entered terminal after exit'

        raw = bytes(transcript)
        assert not any(byte == 10 and (i == 0 or raw[i - 1] != 13)
                       for i, byte in enumerate(raw)), 'Bare LF output'
        assert b'\r\r\n' not in raw, 'Duplicate CR output'
        result = {
            'passed': True,
            'firmware_sha256': hashlib.sha256((ROOT / '.pio/build/s3_player/firmware.bin').read_bytes()).hexdigest(),
            'diagnostic_intervals_seconds': intervals,
            'entry_and_exit_line_endings_tested': ['CRLF', 'LF', 'CR'],
            'quiet_terminal_seconds_per_test': 7,
            'help_and_status_work': True,
            'diagnostics_resume_after_exit': True,
            'crlf_output_verified': True,
            'wifi_settings_changed': False,
        }
        Path('/tmp/somaplayer-usb-terminal-tests.json').write_text(json.dumps(result, indent=2) + '\n')
        print(json.dumps(result, indent=2))
    finally:
        port.close()
        Path('/tmp/somaplayer-terminal-test.bin').write_bytes(transcript)


if __name__ == '__main__':
    main()
