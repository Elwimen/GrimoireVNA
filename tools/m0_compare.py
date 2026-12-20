#!/usr/bin/env python3
# GrimoireVNA: SC-002 comparison for docs/hardware-tests/M0.md (T051). GPL v3 or later.
"""Capture S11 from a NanoVNA over USB, and compare two captures against SC-002.

  m0_compare.py capture OUT.csv [--port /dev/ttyACM0] [--lo 1500000] [--hi 31000000] [--points 101]
      Sweeps lo..hi with the unit's calibration in use and writes frequency, S11 re, im.
      Only NanoVNA-D's own commands (sweep, frequencies, data 0), so it runs the same under
      NanoVNA-D and GrimoireVNA. The unit is found by USB id 0483:5740 unless --port is given.

  m0_compare.py compare GRIMOIRE.csv REFERENCE.csv
      SWR, R and X at every frequency both have, against spec.md SC-002:
        SWR within 0.05 where the reference reads below 3:1;
        R and X within 2 % or 1 ohm, whichever is larger, below 300 MHz;
        the SWR dip within one sweep step.
      Prints each failing point (at most 10 a kind) and PASS or FAIL; exits 1 on FAIL.
"""
import argparse
import sys
import time

Z0 = 50.0


def find_port():
    from serial.tools import list_ports
    for p in list_ports.comports():
        if p.vid == 0x0483 and p.pid == 0x5740:
            return p.device
    sys.exit("no NanoVNA (USB 0483:5740) found; give --port")


def command(s, line, wait=0.5):
    s.reset_input_buffer()
    s.write((line + "\r").encode())
    time.sleep(wait)
    out, last = b"", time.time()
    while time.time() - last < 1.0:
        chunk = s.read(4096)
        if chunk:
            out += chunk
            last = time.time()
            if out.rstrip().endswith(b"ch>"):
                break
    lines = out.decode(errors="replace").replace("\r", "").split("\n")
    return [l for l in lines[1:] if l.strip() and not l.startswith("ch>")]


def capture(args):
    import serial
    port = args.port or find_port()
    s = serial.Serial(port, 115200, timeout=0.2, write_timeout=2)
    command(s, "sweep %d %d %d" % (args.lo, args.hi, args.points), wait=1.0)
    time.sleep(args.settle)               # a few sweeps with the new settings (and their calibration)
    freqs = [int(v) for v in command(s, "frequencies")]
    data = [tuple(float(x) for x in l.split()[:2]) for l in command(s, "data 0")]
    if len(freqs) != args.points or len(data) != args.points:
        sys.exit("got %d frequencies and %d points, wanted %d" % (len(freqs), len(data), args.points))
    with open(args.out, "w") as f:
        f.write("hz,re,im\n")
        for hz, (re, im) in zip(freqs, data):
            f.write("%d,%.9f,%.9f\n" % (hz, re, im))
    print("%s: %d points, %d-%d Hz" % (args.out, len(freqs), freqs[0], freqs[-1]))


def load(path):
    out = {}
    with open(path) as f:
        next(f)
        for line in f:
            hz, re, im = line.strip().split(",")
            out[int(hz)] = complex(float(re), float(im))
    return out


def values(g):
    m = abs(g)
    swr = (1 + m) / (1 - m) if m < 1 else float("inf")
    z = Z0 * (1 + g) / (1 - g) if g != 1 else complex(float("inf"), 0)
    return swr, z.real, z.imag


def compare(args):
    a, b = load(args.grimoire), load(args.reference)
    common = sorted(set(a) & set(b))
    if len(common) < 2:
        sys.exit("the captures share %d frequencies: capture both with the same sweep" % len(common))
    fails = {"swr": [], "r": [], "x": []}
    for hz in common:
        sa, ra, xa = values(a[hz])
        sb, rb, xb = values(b[hz])
        if sb < 3 and abs(sa - sb) > 0.05:
            fails["swr"].append((hz, sa, sb))
        if hz < 300e6:
            if abs(ra - rb) > max(0.02 * abs(rb), 1.0):
                fails["r"].append((hz, ra, rb))
            if abs(xa - xb) > max(0.02 * abs(xb), 1.0):
                fails["x"].append((hz, xa, xb))
    step = common[1] - common[0]
    dip_a = min(common, key=lambda hz: values(a[hz])[0])
    dip_b = min(common, key=lambda hz: values(b[hz])[0])
    dip_ok = abs(dip_a - dip_b) <= step
    for kind, rows in fails.items():
        for hz, va, vb in rows[:10]:
            print("  FAIL %-3s %12d Hz: %.3f here, %.3f reference" % (kind.upper(), hz, va, vb))
        if len(rows) > 10:
            print("  ... %d more %s" % (len(rows) - 10, kind.upper()))
    print("  dip: %d Hz here, %d Hz reference (step %d Hz): %s" % (dip_a, dip_b, step, "ok" if dip_ok else "FAIL"))
    ok = dip_ok and not any(fails.values())
    print("%d points compared: %s" % (len(common), "PASS" if ok else "FAIL"))
    return 0 if ok else 1


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("capture")
    c.add_argument("out")
    c.add_argument("--port")
    c.add_argument("--lo", type=int, default=1500000)
    c.add_argument("--hi", type=int, default=31000000)
    c.add_argument("--points", type=int, default=101)
    c.add_argument("--settle", type=float, default=3.0)
    k = sub.add_parser("compare")
    k.add_argument("grimoire")
    k.add_argument("reference")
    a = p.parse_args()
    if a.cmd == "capture":
        capture(a)
    else:
        sys.exit(compare(a))


if __name__ == "__main__":
    main()
