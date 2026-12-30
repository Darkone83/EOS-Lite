"""Product tag for packed EOS Lite images: 16 bytes at 0x1DF000.

The space is unused in PrometheOS 1.5 and 1.6 images. The tag is in the half of the
image that goes on the board, so software can also read it from there.

    0   4 bytes  EOSP
    4   1        tag format, 1
    5   1        1 = loader, 2 = recovery
    6   3        version: major, minor, patch
    9   3        oldest firmware that works
    12  4        CRC-32 of 0x100000-0x1FFFFF, with the tag itself as FF
"""
import re
import struct
import zlib

TAG_AT, TAG_SIZE = 0x1DF000, 16
# Before this version, the board could miss a bank select of the PrometheOS 1.6.0 kernel.
KERNEL_1_6 = (0, 14, 4)
KINDS = {'loader': (1, (0, 11, 0)), 'recovery': (2, (0, 14, 1))}


def _crc(image):
    half = bytearray(image[0x100000:0x200000])
    half[TAG_AT - 0x100000:TAG_AT - 0x100000 + TAG_SIZE] = b'\xff' * TAG_SIZE
    return zlib.crc32(half)


def _oldest_firmware(image, firmware):
    """The kernel decides too. It has its version near its end since 1.6."""
    m = re.search(rb'__ (\d+)\.(\d+)\.\d+ ', bytes(image[0x1BFF00:0x1C0000]))
    return max(firmware, KERNEL_1_6) if m and tuple(map(int, m.groups())) >= (1, 6) else firmware


def parse(kind, version):
    """Check the arguments. Raises ValueError."""
    if kind not in KINDS:
        raise ValueError('The product must be loader or recovery, not %s.' % kind)
    m = re.fullmatch(r'(\d{1,3})\.(\d{1,3})\.(\d{1,3})', version)
    if not m or max(map(int, m.groups())) > 254:
        raise ValueError('The version must look like 0.4.0, not %s.' % version)
    return kind, tuple(map(int, m.groups()))


def write(image, kind, version):
    """Add the tag to a packed 2 MiB image (a bytearray)."""
    number, firmware = KINDS[kind]
    image[TAG_AT:TAG_AT + TAG_SIZE] = struct.pack(
        '<4sBB3B3BI', b'EOSP', 1, number, *version, *_oldest_firmware(image, firmware), _crc(image))


def read(image):
    """Return (kind, version, oldest firmware), or None without a valid tag."""
    t = struct.unpack('<4sBB3B3BI', image[TAG_AT:TAG_AT + TAG_SIZE])
    if t[0] != b'EOSP' or t[1] != 1 or t[-1] != _crc(image):
        return None
    kind = next((k for k, v in KINDS.items() if v[0] == t[2]), None)
    return (kind, t[3:6], t[6:9]) if kind else None
