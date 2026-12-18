#!/usr/bin/env python3
"""Write a disc-like XDVDFS game partition with files spread across it, and
the same tree as plain files for comparison.

usage: make_disc.py OUT_IMAGE OUT_DIR
"""
import os
import struct
import sys

SECTOR = 2048
TOTAL_SECTORS = 4096
GAP_BYTE = 0xCC
ATTR_DIR = 0x10
ATTR_FILE = 0x20


def pattern(seed, size):
    return bytes((seed * 31 + i * 7) & 0xFF for i in range(size))


# name -> (disc sector, content) for files, (disc sector, children) for folders.
TREE = {
    "default.xbe": (2500, pattern(1, 5000)),
    "empty.txt": (0, b""),
    "media": (3000, {
        "intro.bik": (1200, pattern(2, 3000)),
        "Big.bin": (3500, pattern(3, 3 * SECTOR + 17)),
        "voices": (3100, {
            "a.wav": (1800, pattern(4, SECTOR)),
            "unused": (3300, {}),
        }),
    }),
    "Empty": (3400, {}),
    "zz_last.dat": (1100, pattern(5, 100)),
}
ROOT_SECTOR = 1000


def table_bytes(children, sizes):
    # An empty directory is one sector of padding, as extract-xiso writes it.
    if not children:
        return b"\xff" * SECTOR
    names = sorted(children, key=str.upper)
    order = []

    def place(lo, hi):
        if lo >= hi:
            return None
        mid = (lo + hi) // 2
        node = {"name": names[mid]}
        order.append(node)
        node["left"] = place(lo, mid)
        node["right"] = place(mid + 1, hi)
        return node

    place(0, len(names))
    offset = 0
    for node in order:
        node["offset"] = offset
        offset += (0x0E + len(node["name"]) + 3) & ~3

    out = bytearray()
    for node in order:
        sector, body = children[node["name"]]
        is_dir = isinstance(body, dict)
        size = sizes[id(body)] if is_dir else len(body)
        left = node["left"]["offset"] // 4 if node["left"] else 0
        right = node["right"]["offset"] // 4 if node["right"] else 0
        name = node["name"].encode("ascii")
        entry = struct.pack("<HHIIBB", left, right, sector, size, ATTR_DIR if is_dir else ATTR_FILE, len(name)) + name
        out += entry + b"\xff" * (((len(entry) + 3) & ~3) - len(entry))
    out += b"\xff" * (-len(out) % SECTOR)
    return bytes(out)


def build_tables(children, sizes, tables, sector):
    for _, (sub_sector, body) in children.items():
        if isinstance(body, dict):
            build_tables(body, sizes, tables, sub_sector)
    data = table_bytes(children, sizes)
    sizes[id(children)] = len(data)
    tables.append((sector, data))


def write_files(children, path):
    os.makedirs(path, exist_ok=True)
    for name, (_, body) in children.items():
        if isinstance(body, dict):
            write_files(body, os.path.join(path, name))
        else:
            with open(os.path.join(path, name), "wb") as f:
                f.write(body)


def place_files(children, image):
    for _, (sector, body) in children.items():
        if isinstance(body, dict):
            place_files(body, image)
        elif body:
            image[sector * SECTOR:sector * SECTOR + len(body)] = body


def main():
    image_path, out_dir = sys.argv[1:3]
    image = bytearray([GAP_BYTE]) * (TOTAL_SECTORS * SECTOR)

    sizes, tables = {}, []
    build_tables(TREE, sizes, tables, ROOT_SECTOR)
    for sector, data in tables:
        image[sector * SECTOR:sector * SECTOR + len(data)] = data
    place_files(TREE, image)

    magic = b"MICROSOFT*XBOX*MEDIA"
    descriptor = bytearray(SECTOR)
    descriptor[0:20] = magic
    struct.pack_into("<IIQ", descriptor, 0x14, ROOT_SECTOR, sizes[id(TREE)], 0x01C0FFEE12345678)
    descriptor[0x7EC:0x7EC + 20] = magic
    image[32 * SECTOR:33 * SECTOR] = descriptor

    with open(image_path, "wb") as f:
        f.write(image)
    write_files(TREE, out_dir)


if __name__ == "__main__":
    main()
