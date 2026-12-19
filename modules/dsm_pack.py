#!/usr/bin/env python3
"""Finish a DipStick module: check the header of the raw image and write its CRC-32.

    dsm_pack.py module.bin OUT.DSM

The firmware refuses a file whose CRC, size, base or API version does not match
(vna_modules/dt_mods.c, dt_mod_start). Header layout: vna_modules/dt_mod_api.h.
"""
import struct
import sys
import zlib

MAGIC, API, BASE, SIZE, HDR = 0x314D5344, 1, 0x20006800, 0x1800, 88


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    img = bytearray(open(sys.argv[1], "rb").read())
    if len(img) < HDR:
        sys.exit("too short for a module header")
    magic, api, hdr, base, load, mem, _crc, init = struct.unpack_from("<IHHIIIII", img, 0)
    name = img[28:48].split(b"\0")[0].decode("ascii", "replace")
    errors = []
    if magic != MAGIC: errors.append("no DSM1 magic: is the header first (section .dsm_hdr)?")
    if api != API: errors.append(f"API {api}, this tool knows {API}")
    if hdr != HDR: errors.append(f"header is {hdr} bytes, expected {HDR}")
    if base != BASE: errors.append(f"linked for 0x{base:08x}, expected 0x{BASE:08x}")
    if load != len(img): errors.append(f"header says {load} bytes, the image has {len(img)}")
    if not load <= mem <= SIZE: errors.append(f"needs {mem} bytes of RAM, the firmware has {SIZE}")
    if not BASE + HDR <= init < BASE + len(img): errors.append(f"init at 0x{init:08x} is outside the image")
    if errors:
        sys.exit("\n".join(f"{sys.argv[1]}: {e}" for e in errors))
    struct.pack_into("<I", img, 20, 0)
    crc = zlib.crc32(bytes(img)) & 0xFFFFFFFF
    struct.pack_into("<I", img, 20, crc)
    open(sys.argv[2], "wb").write(img)
    print(f"{sys.argv[2]}: '{name}', {load} bytes in the file, {mem} of {SIZE} bytes of RAM, CRC {crc:08x}")


if __name__ == "__main__":
    main()
