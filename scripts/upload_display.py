#!/usr/bin/env python3
"""Upload the display application through ESP32 USB, without touching Wi-Fi NVS."""
import argparse
from pathlib import Path
import time
import zlib
import serial
from serial.tools import list_ports
from display_firmware import validate_image


def select_port(requested):
    if requested and requested not in ('auto', 'None'):
        return requested
    candidates = [p.device for p in list_ports.comports() if (p.vid, p.pid) == (0x1A86, 0x55D3)]
    if len(candidates) != 1:
        raise RuntimeError('Specify the ESP32 USB port using --upload-port (PlatformIO) or --port')
    return candidates[0]


class Uploader:
    def __init__(self, port):
        self.port = port
        self.pending = bytearray()

    def wait(self, prefix, timeout=8):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            self.pending.extend(self.port.read(self.port.in_waiting or 1))
            while b'\n' in self.pending:
                raw, _, rest = self.pending.partition(b'\n'); self.pending[:] = rest
                line = raw.rstrip(b'\r').decode('ascii', 'replace')
                if line.startswith('SPU1 ERR '):
                    raise RuntimeError(line)
                if line.startswith(prefix):
                    return line
        raise TimeoutError(f'No {prefix!r} response. Check bridge firmware and initial display bootloader installation.')

    def command(self, command, expected, timeout=8, retries=3):
        for attempt in range(retries):
            self.port.write((command + '\n').encode('ascii')); self.port.flush()
            try:
                return self.wait(expected, timeout)
            except TimeoutError:
                if attempt + 1 == retries:
                    raise

    def enter(self):
        # Opening some ESP32 USB-UART ports resets the ESP32; await its console.
        time.sleep(2)
        self.port.write(b'\r\n\x03\r\nupdate-display\r\n'); self.port.flush()
        self.wait('SPU1 BRIDGE READY', 15)
        for _ in range(8):
            self.port.write(b'SPU1 HELLO\n'); self.port.flush()
            try:
                ready = self.wait('SPU1 READY ', 2)
                if ready.split()[2:4] != ['1', 'F207035E']:
                    raise RuntimeError('Unexpected display bootloader board/protocol')
                return
            except TimeoutError:
                continue
        raise RuntimeError('Display bootloader not responding. Install btt_bootstrap once with ST-Link, '
                           'or hold the encoder during display power-on for recovery.')

    def transfer(self, data):
        info = validate_image(data)
        self.command(f"SPU1 BEGIN {len(data)} {zlib.crc32(data):08x}", 'SPU1 ACK BEGIN', 90)
        last_percent = -1
        for offset in range(0, len(data), 128):
            chunk = data[offset:offset + 128]
            self.command(f'SPU1 DATA {offset} {chunk.hex()}', f'SPU1 ACK DATA {offset + len(chunk)}')
            percent = (offset + len(chunk)) * 100 // len(data)
            if percent // 5 != last_percent // 5:
                print(f'Uploading display: {percent}% ({offset + len(chunk)}/{len(data)} bytes)', flush=True)
                last_percent = percent
        print('Verifying staged image and programming display flash...', flush=True)
        # Never blindly resend COMMIT while the single-bank MCU erases flash.
        self.command('SPU1 COMMIT', 'SPU1 ACK COMMIT', 30, retries=1)
        self.wait('SPU1 DONE', 90)
        print(f"Display update verified: {info['bytes']} bytes, CRC32 {info['crc']:08x}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, required=True)
    parser.add_argument('--port', default='')
    args = parser.parse_args()
    data = args.image.read_bytes(); validate_image(data)  # Reject bad images before opening any port.
    port = serial.Serial(); port.port = select_port(args.port); port.baudrate = 115200
    port.timeout = 0.1; port.write_timeout = 10; port.dtr = False; port.rts = False
    port.open(); uploader = Uploader(port); success = False
    try:
        uploader.enter(); uploader.transfer(data); success = True
    finally:
        try:
            if not success: port.write(b'SPU1 ABORT\nSPU1 RUN\n')
            port.write(b'SPU1 EXIT\n'); port.flush()
            uploader.wait('SPU1 BRIDGE END', 3)
        except (OSError, RuntimeError, TimeoutError):
            pass
        port.close()


if __name__ == '__main__':
    main()
