#!/usr/bin/env python3
"""Insert an XPR0 texture into an XBE as the $$XTIMAGE section.

usage: add_title_image.py XBE XPR

The new section header goes right after the existing ones, which follow the
certificate as dashboards expect; header data behind it moves down and every
pointer to it is adjusted. The section data is appended to the file. An XBE
that already has the section is left unchanged.
"""
import struct
import sys

SECTION_NAME = b"$$XTIMAGE"
SECTION_HEADER_SIZE = 0x38
PAGE = 0x1000
# Inserted file with read-only head and tail pages, as the XDK image builder
# marks title images. Dashboards ignore $$XTIMAGE sections without these.
SECTION_FLAGS = 0x38
# Image header fields holding addresses inside the header region.
HEADER_POINTERS = (0x14C, 0x150, 0x154, 0x15C, 0x164, 0x168, 0x16C, 0x170)
# Section header fields holding addresses inside the header region.
SECTION_POINTERS = (0x14, 0x1C, 0x20)
# Image header size cxbe writes; other layouts carry fields this tool does not know.
IMAGE_HEADER_SIZE = 0x178


def align(value, to):
    return (value + to - 1) // to * to


def fail(msg):
    sys.exit(f"add_title_image: {msg}")


def main():
    xbe_path, xpr_path = sys.argv[1:3]
    xbe = bytearray(open(xbe_path, "rb").read())
    xpr = open(xpr_path, "rb").read()

    if xbe[:4] != b"XBEH":
        fail("not an XBE")
    base, headers_size, _ = struct.unpack_from("<III", xbe, 0x104)
    count, table_va = struct.unpack_from("<II", xbe, 0x11C)
    table = table_va - base
    if count == 0 or table < 0 or table + count * SECTION_HEADER_SIZE > headers_size:
        fail("section table missing or outside the headers")

    sections = [bytes(xbe[table + i * SECTION_HEADER_SIZE:table + (i + 1) * SECTION_HEADER_SIZE])
                for i in range(count)]
    for s in sections:
        name_off = struct.unpack_from("<I", s, 0x14)[0] - base
        if not 0 <= name_off < headers_size:
            fail("section name outside the headers")
        if xbe[name_off:name_off + len(SECTION_NAME) + 1] == SECTION_NAME + b"\0":
            print(f"{xbe_path}: {SECTION_NAME.decode()} already present")
            return

    header_limit = min(min(struct.unpack_from("<I", s, 0x04)[0] - base for s in sections),
                       min(struct.unpack_from("<I", s, 0x0C)[0] for s in sections))
    if struct.unpack_from("<I", xbe, 0x110)[0] != IMAGE_HEADER_SIZE:
        fail("unexpected image header size")
    insert = table + count * SECTION_HEADER_SIZE
    shift = SECTION_HEADER_SIZE
    refcounts = align(headers_size + shift, 4)
    name = refcounts + 4
    new_headers_size = name + len(SECTION_NAME) + 1
    if new_headers_size > header_limit:
        fail("no room in the header region")
    if any(xbe[headers_size:new_headers_size]):
        fail("header padding is not empty")

    def moved(va):
        return va + shift if base + insert <= va < base + headers_size else va

    virtual_end = max(struct.unpack_from("<I", s, 0x04)[0] + struct.unpack_from("<I", s, 0x08)[0]
                      for s in sections)
    image_va = align(virtual_end, PAGE)
    raw = align(len(xbe), PAGE)

    # Not preloaded: dashboards read the section from the file.
    header = struct.pack("<IIIIIIIII", SECTION_FLAGS, image_va, len(xpr), raw, len(xpr),
                         base + name, 0, base + refcounts, base + refcounts + 2) + bytes(20)

    region = bytearray(xbe[:insert]) + header + xbe[insert:headers_size]
    region += bytes(refcounts - len(region)) + bytes(4) + SECTION_NAME + b"\0"
    for field in HEADER_POINTERS:
        struct.pack_into("<I", region, field, moved(struct.unpack_from("<I", region, field)[0]))
    for i in range(count):
        for field in SECTION_POINTERS:
            at = table + i * SECTION_HEADER_SIZE + field
            struct.pack_into("<I", region, at, moved(struct.unpack_from("<I", region, at)[0]))
    xbe[:new_headers_size] = region
    struct.pack_into("<II", xbe, 0x108, new_headers_size, align(image_va + len(xpr), PAGE) - base)
    struct.pack_into("<I", xbe, 0x11C, count + 1)
    xbe += bytes(raw - len(xbe)) + xpr
    xbe += bytes(align(len(xbe), PAGE) - len(xbe))
    open(xbe_path, "wb").write(xbe)


if __name__ == "__main__":
    main()
