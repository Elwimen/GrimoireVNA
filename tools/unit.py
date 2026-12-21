#!/usr/bin/env python3
# GrimoireVNA: look at and tap the unit's screen over USB, for on-unit tests. GPL v3 or later.
"""See and tap the screen of a unit running GrimoireVNA, over its USB shell.

  unit.py shot OUT.png|OUT.ppm [--port /dev/ttyACM0] [--alt]
      The screen as it is now, upright (portrait). `capture` reads the panel in landscape
      (firmware/main.c cmd_capture); this turns it back. PNG needs Pillow; .ppm needs nothing.

  unit.py tap X Y [--port ...] [--alt] [--hold 1.0]
      A tap at portrait pixel X, Y (0..319, 0..479, as the screens and the simulator count them),
      sent as `touch` and `release` (drivers/touch.c remote_touch_set). Those take landscape panel
      pixels, which ui/input.c input_to_portrait turns as the screen is turned: --alt for a unit
      set to the other way up (ports at the bottom). The press is held --hold seconds, because both
      commands run between sweeps and a shorter press can end before the screen sees it.

  unit.py put LOCAL PATH [--port ...]
      Copy a file onto the unit's SD card as PATH (e.g. GRIMOIRE/MODULES/DIPS.GVM), with the shell's
      sd_write (firmware/main.c): sent with its size and CRC-32; the unit keeps it only when the
      CRC matches, and the old file stays otherwise.

`shot` and `tap` send only `capture`, `touch` and `release`: they save nothing on the unit.
The unit is found by USB id 0483:5740 unless --port is given.
"""
import argparse
import sys
import time

W, H = 480, 320                      # the panel in landscape, as `capture` reads it


def find_port():
    from serial.tools import list_ports
    for p in list_ports.comports():
        if p.vid == 0x0483 and p.pid == 0x5740:
            return p.device
    sys.exit("no unit (USB 0483:5740) found; give --port")


def settle(s):
    """Wait for the shell's prompt and drop whatever was queued before it. After a start the unit
    holds its greeting until the port is opened; read late, it would land in front of a command's
    answer (a capture then came out shifted by the greeting's length)."""
    s.reset_input_buffer()
    s.write(b"\r")
    out, t = b"", time.time()
    while time.time() - t < 3:
        out += s.read(256)
        if out.rstrip().endswith(b"ch>"):
            break
    time.sleep(0.05)
    s.reset_input_buffer()


def command(s, line):
    settle(s)
    s.write((line + "\r").encode())
    out, t = b"", time.time()
    while b"ch>" not in out and time.time() - t < 5:
        out += s.read(1)


def shot(s, path, alt):
    settle(s)
    s.write(b"capture\r")
    echo = b""
    while not echo.endswith(b"capture\r\n"):    # the pixels start right after the command's own echo
        c = s.read(1)
        if not c:
            sys.exit("no answer to capture")
        echo += c
    n, data = W * H * 2, b""
    while len(data) < n:
        c = s.read(n - len(data))
        if not c:
            sys.exit("capture stopped after %d of %d bytes" % (len(data), n))
        data += c
    tail = s.read(8)
    if b"ch>" not in tail:                       # the prompt follows the last pixel, or the bytes were off
        sys.exit("capture: no prompt after the picture (got %r): not trusted" % tail)
    # Landscape pixel (lx, ly) is portrait (319 - ly, lx), ports on top; (ly, 479 - lx) with --alt
    rgb = bytearray(W * H * 3)
    for py in range(W):
        for px in range(H):
            lx, ly = (py, H - 1 - px) if not alt else (W - 1 - py, px)
            i = 2 * (ly * W + lx)
            v = (data[i] << 8) | data[i + 1]
            o = 3 * (py * H + px)
            rgb[o] = (v >> 11 & 31) * 255 // 31
            rgb[o + 1] = (v >> 5 & 63) * 255 // 63
            rgb[o + 2] = (v & 31) * 255 // 31
    if path.lower().endswith(".ppm"):
        with open(path, "wb") as f:
            f.write(b"P6 %d %d 255\n" % (H, W) + bytes(rgb))
    else:
        from PIL import Image
        Image.frombytes("RGB", (H, W), bytes(rgb)).save(path)
    print(path)


def tap(s, x, y, alt, hold):
    if not (0 <= x < H and 0 <= y < W):
        sys.exit("X 0..%d, Y 0..%d" % (H - 1, W - 1))
    lx, ly = (y, H - 1 - x) if not alt else (W - 1 - y, x)
    command(s, "touch %d %d" % (lx, ly))
    time.sleep(hold)
    command(s, "release %d %d" % (lx, ly))


def put(s, local, path):
    import zlib
    data = open(local, "rb").read()
    settle(s)
    s.write(("sd_write %s %d 0x%08x\r" % (path, len(data), zlib.crc32(data))).encode())
    out, t = b"", time.time()
    while b"ready" not in out and b"err" not in out and time.time() - t < 5:
        out += s.read(1)
    if b"ready" not in out:
        sys.exit("refused: " + out.decode(errors="replace").strip())
    time.sleep(0.05)
    s.write(data)
    out, t = b"", time.time()
    while b"ch>" not in out and time.time() - t < 15:
        out += s.read(1)
    reply = out.decode(errors="replace").replace("ch>", "").strip()
    print(reply)
    if not reply.startswith("OK"):
        sys.exit(1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("shot")
    a.add_argument("out")
    b = sub.add_parser("tap")
    b.add_argument("x", type=int)
    b.add_argument("y", type=int)
    b.add_argument("--hold", type=float, default=1.0)
    for p in (a, b):
        p.add_argument("--port")
        p.add_argument("--alt", action="store_true", help="the unit is set to the other way up")
    c = sub.add_parser("put")
    c.add_argument("local")
    c.add_argument("path")
    c.add_argument("--port")
    args = ap.parse_args()
    import serial
    s = serial.Serial(args.port or find_port(), 115200, timeout=3, write_timeout=2)
    if args.cmd == "put":
        put(s, args.local, args.path)
    elif args.cmd == "shot":
        shot(s, args.out, args.alt)
    else:
        tap(s, args.x, args.y, args.alt, args.hold)


if __name__ == "__main__":
    main()
