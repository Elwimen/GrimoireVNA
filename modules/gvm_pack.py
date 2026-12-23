#!/usr/bin/env python3
# GrimoireVNA: finish a card module (T100), from DipStick's overlay-poc modules/dsm_pack.py. GPL v3 or later.
"""Check the header of a module's raw image and write its CRC-32.

    gvm_pack.py module.bin OUT.GVM

The firmware refuses a file whose magic, API version, base, sizes, entry point or CRC do not match
(firmware/modules/loader.c, gv_check; contracts/module-api.md). Header: modules/grimoire_module.h.
"""
import struct
import sys
import zlib

MAGIC, API, BASE, SIZE, HDR = 0x314D5647, 1, 0x20006800, 0x3800, 96


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    img = bytearray(open(sys.argv[1], "rb").read())
    if len(img) < HDR:
        sys.exit("too short for a module header")
    magic, api, hdr, base, load, mem, _crc, init = struct.unpack_from("<IHHIIIII", img, 0)
    name = img[28:48].split(b"\0")[0].decode("utf-8", "replace")
    ident = img[88:92].decode("ascii", "replace")
    version, flags = struct.unpack_from("<HH", img, 92)
    errors = []
    if magic != MAGIC: errors.append("no GVM1 magic: is the header first (section .gvm_hdr)?")
    if api != API: errors.append(f"API {api}, this tool knows {API}")
    if hdr != HDR: errors.append(f"header is {hdr} bytes, expected {HDR}")
    if base != BASE: errors.append(f"linked for 0x{base:08x}, expected 0x{BASE:08x}")
    if load != len(img): errors.append(f"header says {load} bytes, the image has {len(img)}")
    if not load <= mem <= SIZE: errors.append(f"needs {mem} bytes of RAM, the firmware has {SIZE}")
    if not (init & 1): errors.append(f"init at 0x{init:08x} is not Thumb code")
    if not BASE + HDR <= (init & ~1) < BASE + len(img): errors.append(f"init at 0x{init:08x} is outside the image")
    if not ident.isprintable() or len(ident.strip()) == 0: errors.append(f"id {ident!r} is not four characters")
    if flags: errors.append(f"flags 0x{flags:04x}: a card module has none")
    if errors:
        sys.exit("\n".join(f"{sys.argv[1]}: {e}" for e in errors))
    struct.pack_into("<I", img, 20, 0)
    crc = zlib.crc32(bytes(img)) & 0xFFFFFFFF
    struct.pack_into("<I", img, 20, crc)
    open(sys.argv[2], "wb").write(img)
    print(f"{sys.argv[2]}: '{name}' {ident} v{version}, {load} bytes in the file, {mem} of {SIZE} bytes of RAM, CRC {crc:08x}" + ("; over 6 KB: only for units with 40 KB of RAM" if mem > 0x1800 else ""))


if __name__ == "__main__":
    main()
