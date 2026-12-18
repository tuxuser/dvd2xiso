#!/usr/bin/env python3
"""Generate synthetic test fixtures: an XBE with a title image section."""
import struct
import sys
from pathlib import Path

BASE = 0x10000
SECTION_HEADER_SIZE = 0x38


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def xpr_dxt1_8x4():
    # Two DXT1 blocks: red/blue four-color block, then a three-color block
    # with transparent texels (c0 <= c1).
    block0 = struct.pack("<HHI", rgb565(255, 0, 0), rgb565(0, 0, 255), 0b11100100 * 0x01010101)
    block1 = struct.pack("<HHI", rgb565(0, 0, 0), rgb565(255, 255, 255), 0xFFFFFFFF)
    data = block0 + block1
    header_size = 0x14 + 0x0C
    # Format: DXT1 (0x0C), 1 mip level, log2 width 3, log2 height 2.
    fmt = (0x0C << 8) | (1 << 16) | (3 << 20) | (2 << 24)
    resource = struct.pack("<IIIII", 0x00040001, 0, 0, fmt, 0)
    head = b"XPR0" + struct.pack("<II", header_size + len(data), header_size) + resource
    return head.ljust(header_size, b"\xad") + data


def titled_xbe():
    image = xpr_dxt1_8x4()
    title = "Test Title \u00e9!"
    cert_off = 0x180
    sections_off = 0x300
    names_off = 0x380
    headers_size = 0x400
    image_off = 0x1000

    buf = bytearray(headers_size)
    buf[0:4] = b"XBEH"
    struct.pack_into("<IIIII", buf, 0x104, BASE, headers_size, 0x2000, 0x178, 0)
    struct.pack_into("<III", buf, 0x118, BASE + cert_off, 1, BASE + sections_off)

    struct.pack_into("<III", buf, cert_off, 0x1D0, 0, 0x4D530064)
    encoded = title.encode("utf-16le")
    buf[cert_off + 0x0C:cert_off + 0x0C + len(encoded)] = encoded

    struct.pack_into("<IIIIIIIII", buf, sections_off,
                     0, 0x20000, len(image), image_off, len(image),
                     BASE + names_off, 0, 0, 0)
    name = b"$$XTIMAGE\0"
    buf[names_off:names_off + len(name)] = name

    out = bytes(buf).ljust(image_off, b"\0") + image
    return out


def main(out_dir):
    Path(out_dir, "titled.xbe").write_bytes(titled_xbe())


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else str(Path(__file__).parent))
