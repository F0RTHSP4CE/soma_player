"""Shared display image format; no hardware access."""
import argparse
from pathlib import Path
import struct
import zlib

APP_BASE = 0x08010000
APP_BYTES = 192 * 1024
HEADER_OFFSET = 512
HEADER = struct.Struct('<8s6I')
MAGIC = b'SPUIAPP1'
BOARD = 0xF207035E
CRC_OFFSET = HEADER_OFFSET + 20


def image_crc(data):
    normalized = bytearray(data)
    normalized[CRC_OFFSET:CRC_OFFSET + 4] = b'\0' * 4
    return zlib.crc32(normalized)


def validate_image(data):
    if not HEADER_OFFSET + HEADER.size <= len(data) <= APP_BYTES:
        raise ValueError('Display image size is outside the application partition')
    magic, board, address, size, crc, version, reserved = HEADER.unpack_from(data, HEADER_OFFSET)
    if (magic, board, address, size, version, reserved) != (MAGIC, BOARD, APP_BASE, len(data), 1, 0):
        raise ValueError('Not a sealed TFT35-E3 STM32F207 bootloader application image')
    sp, pc = struct.unpack_from('<II', data)
    if not (0x20000000 < sp <= 0x20020000 and sp % 8 == 0 and pc & 1 and
            APP_BASE + HEADER_OFFSET + HEADER.size <= (pc & ~1) < APP_BASE + len(data)):
        raise ValueError('Invalid application vectors')
    if image_crc(data) != crc:
        raise ValueError('Display image CRC mismatch')
    return {'bytes': len(data), 'crc': zlib.crc32(data), 'image_crc': crc}


def patch_image(path):
    path = Path(path)
    data = bytearray(path.read_bytes())
    if len(data) < HEADER_OFFSET + HEADER.size or data[HEADER_OFFSET:HEADER_OFFSET + 8] != MAGIC:
        raise ValueError('Firmware manifest missing; check the relocated linker script')
    HEADER.pack_into(data, HEADER_OFFSET, MAGIC, BOARD, APP_BASE, len(data), 0, 1, 0)
    struct.pack_into('<I', data, CRC_OFFSET, image_crc(data))
    info = validate_image(data)
    path.write_bytes(data)
    print(f"Sealed display image: {info['bytes']} bytes, CRC32 {info['crc']:08x}")


def combine(bootloader, application):
    validate_image(application)
    if len(bootloader) < 8 or len(bootloader) > 65536:
        raise ValueError('Bootloader exceeds its reserved 64 KiB')
    sp, pc = struct.unpack_from('<II', bootloader)
    if not (0x20000000 < sp <= 0x20020000 and sp % 8 == 0 and pc & 1 and
            0x08000008 <= (pc & ~1) < APP_BASE):
        raise ValueError('Invalid bootloader vectors')
    return bootloader + b'\xff' * (65536 - len(bootloader)) + application


def require_direct_image(path):
    data = Path(path).read_bytes()
    if len(data) >= 8 and struct.unpack_from('<I', data, 4)[0] >= APP_BASE:
        raise RuntimeError('This legacy SWD tool cannot program a relocated display image at 0x08000000. '
                           'Use btt_player USB upload or the btt_bootstrap initial installer.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--patch', type=Path, required=True)
    patch_image(parser.parse_args().patch)
