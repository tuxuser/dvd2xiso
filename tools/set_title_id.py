#!/usr/bin/env python3
"""Set the certificate title ID of an XBE.

usage: set_title_id.py XBE TITLE_ID

cxbe always writes 0xFFFF0002, which every nxdk program shares; dashboards
keep per-title data such as cached icons under the title ID.
"""
import struct
import sys


def main():
    path, value = sys.argv[1], int(sys.argv[2], 0)
    xbe = bytearray(open(path, "rb").read())
    if xbe[:4] != b"XBEH":
        sys.exit("set_title_id: not an XBE")
    base, headers_size = struct.unpack_from("<II", xbe, 0x104)
    cert = struct.unpack_from("<I", xbe, 0x118)[0] - base
    if not 0 <= cert <= headers_size - 0x0C:
        sys.exit("set_title_id: certificate outside the headers")
    struct.pack_into("<I", xbe, cert + 0x08, value)
    open(path, "wb").write(xbe)


if __name__ == "__main__":
    main()
