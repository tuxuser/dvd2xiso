#!/usr/bin/env python3
"""Draw the dvd2xiso title image and write it as a DXT1 XPR0 texture.

usage: make_icon.py FONT_HEADER OUT_XPR OUT_PNG
FONT_HEADER is nxdk's lib/hal/font_unscii_16.h.
"""
import math
import re
import struct
import sys
import zlib

SIZE = 128
SS = 4  # supersampling factor
BIG = SIZE * SS

TRANSPARENT = (0, 0, 0, 0)
GREEN = (92, 220, 72)
DARK_GREEN = (30, 120, 30)
WHITE = (245, 248, 245)


def load_font(path):
    text = open(path, encoding="ascii").read()
    body = re.sub(r"//[^\n]*", "", text.split("#define FONT_VMIRROR")[1])
    data = [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", body)]
    return [data[i * 16:(i + 1) * 16] for i in range(len(data) // 16)]


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def background(x, y):
    """Rounded square with a vertical green gradient and a light rim."""
    r = 72
    m = 4
    cx = min(max(x, m + r), BIG - m - r)
    cy = min(max(y, m + r), BIG - m - r)
    d = math.hypot(x - cx, y - cy)
    if d > r:
        return TRANSPARENT
    if d > r - 10:
        return GREEN + (255,)
    return lerp((14, 58, 14), (4, 18, 6), y / BIG) + (255,)


def disc(x, y, base):
    cx, cy, radius = 256, 206, 168
    dx, dy = x - cx, y - cy
    d = math.hypot(dx, dy)
    if d > radius or d < 26:
        return base
    if d > radius - 10:
        return (150, 156, 162, 255)
    if d < 62:
        return (176, 182, 188, 255) if d > 56 or d < 32 else (120, 126, 132, 255)
    angle = math.atan2(dy, dx)
    sheen = 0.5 + 0.5 * math.sin(2 * angle + 0.6)
    rainbow = 0.5 + 0.5 * math.sin(d / 9.0)
    c = lerp((150, 160, 172), (236, 240, 246), sheen)
    return lerp(c, (200, 230, 210), 0.15 * rainbow) + (255,)


def badge(x, y, base):
    """Green circle with a white down arrow: data leaving the disc."""
    cx, cy, radius = 372, 300, 70
    d = math.hypot(x - cx, y - cy)
    if d > radius:
        return base
    if d > radius - 8:
        return (8, 40, 8, 255)
    lx, ly = x - cx, y - cy
    shaft = abs(lx) <= 12 and -42 <= ly <= 6
    head = 0 <= ly - 2 <= 38 and abs(lx) <= 38 - (ly - 2)
    if shaft or head:
        return WHITE + (255,)
    return lerp(GREEN, DARK_GREEN, (ly + radius) / (2 * radius)) + (255,)


def label(font, x, y, base):
    text = "dvd2xiso"
    sx, sy = 6, 4
    left, top = (BIG - len(text) * 8 * sx) // 2, 404
    col, row = (x - left) // sx, (y - top) // sy
    if not (0 <= row < 16 and 0 <= col < len(text) * 8):
        return base
    ch = text[col // 8]
    if font[ord(ch)][row] & (0x80 >> (col % 8)):
        return (GREEN if ch == "2" else WHITE) + (255,)
    return base


def render(font):
    big = []
    for y in range(BIG):
        line = []
        for x in range(BIG):
            p = background(x, y)
            if p[3]:
                p = disc(x, y, p)
                p = badge(x, y, p)
                p = label(font, x, y, p)
            line.append(p)
        big.append(line)

    out = []
    for y in range(SIZE):
        line = []
        for x in range(SIZE):
            acc = [0, 0, 0, 0]
            for yy in range(SS):
                for xx in range(SS):
                    p = big[y * SS + yy][x * SS + xx]
                    for i in range(3):
                        acc[i] += p[i] * p[3]
                    acc[3] += p[3]
            a = acc[3] / (SS * SS)
            if acc[3] == 0:
                line.append(TRANSPARENT)
            else:
                line.append(tuple(int(acc[i] / acc[3]) for i in range(3)) + (int(a),))
        out.append(line)
    return out


def to565(c):
    return ((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)


def from565(v):
    r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
    return ((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))


def dist(a, b):
    return sum((a[i] - b[i]) ** 2 for i in range(3))


def encode_block(texels):
    opaque = [t[:3] for t in texels if t[3] >= 128]
    transparent = len(opaque) < 16
    if not opaque:
        return struct.pack("<HHI", 0, 0, 0xFFFFFFFF)

    best = (opaque[0], opaque[0])
    for a in opaque:
        for b in opaque:
            if dist(a, b) > dist(*best):
                best = (a, b)
    c0, c1 = to565(best[0]), to565(best[1])

    if transparent or c0 == c1:
        c0, c1 = min(c0, c1), max(c0, c1)
        e0, e1 = from565(c0), from565(c1)
        palette = [e0, e1, tuple((e0[i] + e1[i]) // 2 for i in range(3)), None]
    else:
        if c0 < c1:
            c0, c1 = c1, c0
        e0, e1 = from565(c0), from565(c1)
        palette = [e0, e1,
                   tuple((2 * e0[i] + e1[i]) // 3 for i in range(3)),
                   tuple((e0[i] + 2 * e1[i]) // 3 for i in range(3))]

    indices = 0
    for i, t in enumerate(texels):
        if t[3] < 128:
            idx = 3
        else:
            idx = min((k for k in range(4) if palette[k] is not None), key=lambda k: dist(palette[k], t[:3]))
        indices |= idx << (2 * i)
    return struct.pack("<HHI", c0, c1, indices)


def encode_xpr(img):
    data = bytearray()
    for by in range(0, SIZE, 4):
        for bx in range(0, SIZE, 4):
            data += encode_block([img[by + y][bx + x] for y in range(4) for x in range(4)])
    log2 = SIZE.bit_length() - 1
    # 2D texture, DMA context A, border source color, DXT1, one mip level.
    fmt = 0x29 | (0x0C << 8) | (1 << 16) | (log2 << 20) | (log2 << 24)
    # XDK layout: resource headers end with 0xFFFFFFFF, data starts at 0x800.
    header_size = 0x800
    resource = struct.pack("<IIIII", 0x00040001, 0, 0, fmt, 0) + struct.pack("<I", 0xFFFFFFFF)
    head = b"XPR0" + struct.pack("<II", header_size + len(data), header_size) + resource
    return head.ljust(header_size, b"\xad") + bytes(data)


def write_png(path, img):
    raw = b"".join(b"\0" + bytes(c for p in line for c in p) for line in img)

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))

    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    open(path, "wb").write(png)


def main():
    font_path, xpr_path, png_path = sys.argv[1:4]
    img = render(load_font(font_path))
    open(xpr_path, "wb").write(encode_xpr(img))
    write_png(png_path, img)


if __name__ == "__main__":
    main()
