#!/usr/bin/env python3
# GrimoireVNA: how fast the unit's I2C bus can go before it makes errors (owner, 2026-12-23). GPL v3 or later.
"""i2c_speed.py [--rounds 2000] [--port PORT]

For a unit flashed with a test build (make -C firmware I2C_SPEED_TEST=1 BUILDDIR=build_i2c). Tries the
clock generator and the codec at one speed after another: patterns written at that speed and read back
at a safe one, then the other way round. Speeds are measured, not calculated. A wrong register address
at too high a speed can land in a register that is used: switch the unit off and on afterwards.
"""
import argparse
import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import serial
import unit

# SCL high and low, in 72ths of a microsecond less one; the bus's own delays come on top
STEPS = [(80, 100), (40, 65), (34, 55), (28, 46), (24, 39), (20, 33), (17, 28), (14, 24), (12, 20), (10, 17), (8, 14), (6, 11), (5, 9), (4, 7), (3, 5), (2, 4), (1, 3)]


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--rounds', type=int, default=2000)
    a.add_argument('--port')
    a = a.parse_args()
    s = serial.Serial(a.port or unit.find_port(), 115200, timeout=30)

    def cmd(c):
        unit.settle(s)
        s.write(c.encode() + b'\r')
        b = b''
        while not b.rstrip().endswith(b'ch>'):
            r = s.read(1)
            if not r:
                sys.exit('no answer: switch the unit off and on')
            b += r
        return b.decode(errors='replace')
    if 'i2cspeed' not in cmd('help'):
        sys.exit('this is not a test build (I2C_SPEED_TEST=1)')
    for chip, name, bits in ((0, 'clock generator', 92), (1, 'codec', 29)):
        print(f'{name}: {a.rounds} rounds each\n    kHz  wrong writes  wrong reads  no answer  stuck')
        bad = 0
        for hi, lo in STEPS:
            d = min(10, lo // 5)
            t = d << 20 | d << 16 | hi << 8 | lo
            v = next(l for l in cmd(f'i2cspeed {chip} {t} {a.rounds}').splitlines() if l.startswith('holds')).split()
            v = dict(zip(v[::2], map(int, v[1::2])))
            if not v['holds']:
                print('  its spare register does not keep a value: cannot be judged')
                break
            khz = bits * a.rounds / (v['ticks'] * 10) * 1000 if v['ticks'] else 0
            print(f"  {khz:5.0f}  {v['write']:12}  {v['read']:11}  {v['noanswer']:9}  {v['stuck']:5}" + ('   <- used now' if (hi, lo) == (40, 65) else ''))
            bad += v['write'] + v['read'] + v['noanswer'] + v['stuck'] > a.rounds // 2
            if bad >= 2:
                break
        time.sleep(0.2)
    print(cmd('info').splitlines()[-2])


if __name__ == '__main__':
    main()
