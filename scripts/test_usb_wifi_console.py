#!/usr/bin/env python3
"""Exercise USB Wi-Fi setup without reading or supplying the user's password.

Requires a working initial connection. Saves that working profile, checks an
invalid/failed setup and cancel/scan, then resets the ESP32 to verify persistence.
SSID/status output stays in /tmp; the JSON report contains no network names/keys.
"""
import argparse
import datetime
import json
from pathlib import Path
import secrets
import time
from zoneinfo import ZoneInfo
import serial

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', required=True)
    parser.add_argument('--run', action='store_true', required=True)
    args = parser.parse_args()
    port = serial.Serial()
    port.port = args.port; port.baudrate = 115200; port.timeout = 0.1
    port.dtr = False; port.rts = False; port.open()
    transcript = ''
    checks = []

    def read_until(needle, timeout=10):
        nonlocal transcript
        output = ''; deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = port.read(port.in_waiting or 1).decode('utf-8', errors='replace')
            transcript += data; output += data
            if needle in output:
                return output
        raise RuntimeError(f'Console response timeout waiting for {needle!r}; see /tmp/somaplayer-usb-wifi-console-test.log')

    def send(text, needle='soma> ', timeout=10):
        port.write(text.encode()); port.flush()
        return read_until(needle, timeout)

    def status():
        output = send('status\r\n', 'Wi-Fi:')
        if 'soma> ' not in output:
            output += read_until('soma> ')
        return output

    def connected(timeout=35):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            result = status()
            if 'Wi-Fi: connected;' in result:
                return result
            time.sleep(0.5)
        raise RuntimeError('Working Wi-Fi connection not restored; console transcript is in /tmp')

    try:
        time.sleep(1.5)  # Opening the board's serial port can reset it; await Serial.begin.
        send('\r\n')  # Enter terminal mode; diagnostics are silent until exit.
        send('\x03')  # Return any unfinished terminal dialog to the command prompt.
        before = connected()
        send('help\r\n')
        checks.append('USB help/status responsive on working connection')
        send('wifi\r\n', 'SSID:')
        send('Console Validation Network\r\n', 'Password (masked; Enter for open):')
        short = 'zX!7'
        output = send(short + '\r\n', 'Use 8-63 bytes')
        assert short not in output and '****' in output
        send('\x03', 'Cancelled; previous Wi-Fi unchanged.')
        connected(); checks.append('Masked password validation and Ctrl-C cancellation')
        send('forget\r\n', 'Type YES')
        send('NO\r\n', 'Cancelled; previous Wi-Fi unchanged.')
        connected(); checks.append('Forget confirmation cancellation preserves credentials')
        send('save\r\n', 'Current working Wi-Fi saved for future boots.')
        assert 'saved on ESP32' in connected()
        checks.append('Current working profile saved without reading its password')
        send('scan\r\n', 'Scan complete.', 25)
        connected(); checks.append('Asynchronous Wi-Fi network scan')
        send('wifi\r\n', 'SSID:')
        missing = '__SomaTest_' + secrets.token_hex(6)
        send(missing + '\r\n', 'Password (masked; Enter for open):')
        test_password = 'OnlyForConsoleTest9!'
        output = send(test_password + '\r\n', 'Connection failed.', 35)
        assert test_password not in output
        assert 'saved on ESP32' in connected()
        checks.append('Failed new credentials retain and restore previous saved network')
        send('exit\r\n', 'Diagnostics resumed.')
        reboot_start = len(transcript)
        port.rts = True; time.sleep(0.1); port.rts = False
        read_until('SomaPlayer integrated I2S player:', 15)
        if '[buffer] Playback released:' not in transcript[reboot_start:]:
            read_until('[buffer] Playback released:', 30)
        send('\r\n')
        assert 'saved on ESP32' in connected()
        send('exit\r\n', 'Diagnostics resumed.')
        checks.append('Reset reloads saved credentials and buffered audio resumes')
        result = {'captured_at': datetime.datetime.now(ZoneInfo('Asia/Tbilisi')).isoformat(),
                  'passed': True, 'checks': checks,
                  'password_values_recorded': False, 'network_names_in_report': False,
                  'scope': 'Live USB console, failed association rollback, saved working profile and reboot; no user password read or entered'}
        Path('/tmp/somaplayer-usb-wifi-console-tests.json').write_text(json.dumps(result, indent=2) + '\n')
        print(json.dumps(result, indent=2))
    finally:
        port.close()
        Path('/tmp/somaplayer-usb-wifi-console-test.log').write_text(transcript)


if __name__ == '__main__':
    main()
