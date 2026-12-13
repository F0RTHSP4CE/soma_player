"""Exercise the real Python uploader against the real portable C++ update engine."""
import contextlib
import io
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
from display_firmware import validate_image, combine, require_direct_image
from upload_display import Uploader


class Port:
    def __init__(self, process):
        self.process = process
        self.buffer = bytearray()
        self.first_data_sends = 0

    @property
    def in_waiting(self):
        return len(self.buffer)

    def write(self, data):
        if b'update-display' in data:
            self.buffer.extend(b'Preparing display update bridge...\r\nSPU1 BRIDGE READY\r\n')
        else:
            if data.startswith(b'SPU1 DATA 0 '): self.first_data_sends += 1
            self.process.stdin.write(data); self.process.stdin.flush()
        return len(data)

    def flush(self):
        pass

    def read(self, count):
        if self.buffer:
            data = bytes(self.buffer[:count]); del self.buffer[:count]; return data
        if not select.select([self.process.stdout], [], [], .01)[0]: return b''
        return os.read(self.process.stdout.fileno(), max(1, min(count, 17)))


class FastUploader(Uploader):
    def command(self, command, expected, timeout=8, retries=3):
        return super().command(command, expected, timeout=.2, retries=retries)


def main():
    application = (ROOT / '.pio/build/btt_player/firmware.bin').read_bytes()
    boot = (ROOT / '.pio/build/btt_bootloader/firmware.bin').read_bytes()
    validate_image(application)
    assert combine(boot, application)[65536:] == application
    try:
        require_direct_image(ROOT / '.pio/build/btt_player/firmware.bin')
        raise AssertionError('Legacy SWD guard accepted a relocated image')
    except RuntimeError:
        pass
    for offset in (0, 4, 512, 520, 532, len(application) - 1):
        damaged = bytearray(application); damaged[offset] ^= 1
        try:
            validate_image(damaged)
            raise AssertionError('Corrupt image accepted')
        except ValueError:
            pass
    with tempfile.TemporaryDirectory(prefix='somaplayer-update-test-') as folder:
        output = Path(folder) / 'programmed.bin'
        process = subprocess.Popen(['/tmp/somaplayer-firmware-update-tests', '--serve', str(output)],
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
        try:
            port = Port(process)
            uploader = FastUploader(port)
            with patch('upload_display.time.sleep'), contextlib.redirect_stdout(io.StringIO()):
                uploader.enter(); uploader.transfer(application)
            assert process.wait(timeout=5) == 0
            assert port.first_data_sends == 2, 'Missing lost-ACK retransmission'
            assert output.read_bytes() == application, 'Programmed bytes differ from sealed image'
        finally:
            if process.poll() is None: process.kill(); process.wait()
            process.stdin.close(); process.stdout.close()
    print('PC upload, boot-engine integration, lost ACK, image sealing and legacy SWD guard tests passed')


if __name__ == '__main__':
    main()
