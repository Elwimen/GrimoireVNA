#!/usr/bin/env python3
# GrimoireVNA: the main menu's icons, SVG line drawings to 1-bit masks (T128). GPL v3 or later.
"""Turn firmware/ui/icons/src/*.svg into firmware/ui/icons/icons.c and icons.h (part B).

  tools/icongen/icongen.py           write icons.c and icons.h, print the size
  tools/icongen/icongen.py --check   fail if they are not what the sources give (CI, host tests)
  tools/icongen/icongen.py --png DIR also write each icon as a PNG, for people to look at

Each source is one <path> on a 24 x 24 viewBox, drawn with a 1.5 stroke, square caps and miter
joins (the design canvas's Main board, FR-026). The path is flattened (M L H V C S A Z, absolute
and relative), every segment drawn 8 times larger as a rectangle with its square caps, then
reduced to SIZE x SIZE: a pixel is on when at least half of it is covered. Rows are MSB first,
STRIDE bytes each, as gfx_bits() draws them. Needs Pillow only.
"""
import argparse
import math
import os
import re
import sys

from PIL import Image, ImageDraw

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
SRC = os.path.join(ROOT, 'firmware', 'ui', 'icons', 'src')
OUT = os.path.join(ROOT, 'firmware', 'ui', 'icons')
SIZE = 28                     # the tile's icon, pixels (the board's 28 px)
STRIDE = (SIZE + 7) // 8
SS = 8                        # supersampling
VIEW = 24.0
STROKE = 1.5

# The menu's order (contracts/ui-screens.md "Main menu"): the id is the index
ORDER = ['antenna', 'tune', 'multi', 'charts', 'saved',
         'cable', 'coax', 'lossgain', 'filter', 'choke', 'modules',
         'calibrate', 'settings', 'usbdrive', 'about', 'dips', 'rlc']


def tokens(d):
    for m in re.finditer(r'[MmLlHhVvCcSsAaZz]|-?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?', d):
        yield m.group(0)


def arc(p0, rx, ry, phi, large, sweep, p1, n=24):
    """Points of an SVG elliptical arc from p0 to p1 (the endpoint parameterisation, SVG 1.1 F.6.5)."""
    (x1, y1), (x2, y2) = p0, p1
    if rx == 0 or ry == 0 or (x1, y1) == (x2, y2):
        return [p1]
    rx, ry = abs(rx), abs(ry)
    c, s = math.cos(math.radians(phi)), math.sin(math.radians(phi))
    dx, dy = (x1 - x2) / 2, (y1 - y2) / 2
    x1p, y1p = c * dx + s * dy, -s * dx + c * dy
    lam = (x1p / rx) ** 2 + (y1p / ry) ** 2
    if lam > 1:
        rx, ry = rx * math.sqrt(lam), ry * math.sqrt(lam)
    num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p
    den = rx * rx * y1p * y1p + ry * ry * x1p * x1p
    co = math.sqrt(max(0.0, num / den)) * (-1 if large == sweep else 1)
    cxp, cyp = co * rx * y1p / ry, -co * ry * x1p / rx
    cx, cy = c * cxp - s * cyp + (x1 + x2) / 2, s * cxp + c * cyp + (y1 + y2) / 2

    def ang(ux, uy, vx, vy):
        a = math.atan2(ux * vy - uy * vx, ux * vx + uy * vy)
        return a
    t1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry)
    dt = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry)
    if not sweep and dt > 0:
        dt -= 2 * math.pi
    elif sweep and dt < 0:
        dt += 2 * math.pi
    k = max(4, int(abs(dt) / (2 * math.pi) * 48)) if n else n
    out = []
    for i in range(1, k + 1):
        t = t1 + dt * i / k
        xe, ye = rx * math.cos(t), ry * math.sin(t)
        out.append((c * xe - s * ye + cx, s * xe + c * ye + cy))
    return out


def cubic(p0, c1, c2, p1, n=16):
    out = []
    for i in range(1, n + 1):
        t = i / n
        u = 1 - t
        out.append((u ** 3 * p0[0] + 3 * u * u * t * c1[0] + 3 * u * t * t * c2[0] + t ** 3 * p1[0],
                    u ** 3 * p0[1] + 3 * u * u * t * c1[1] + 3 * u * t * t * c2[1] + t ** 3 * p1[1]))
    return out


def polylines(d):
    """The path as a list of polylines (lists of points)."""
    toks = list(tokens(d))
    i, cmd = 0, None
    cur = start = (0.0, 0.0)
    last_c2 = None
    lines, line = [], []

    def num():
        nonlocal i
        v = float(toks[i])
        i += 1
        return v
    while i < len(toks):
        if re.match(r'[A-Za-z]', toks[i]):
            cmd = toks[i]
            i += 1
            if cmd in 'Zz':
                line.append(start)
                cur = start
                lines.append(line)
                line = [cur]
                continue
        rel = cmd.islower()
        C = cmd.upper()
        ox, oy = cur if rel else (0.0, 0.0)
        if C == 'M':
            if len(line) > 1:
                lines.append(line)
            cur = (ox + num(), oy + num())
            start = cur
            line = [cur]
            cmd = 'l' if rel else 'L'          # further pairs are lines
        elif C == 'L':
            cur = (ox + num(), oy + num())
            line.append(cur)
        elif C == 'H':
            cur = ((cur[0] if rel else 0) + num(), cur[1])
            line.append(cur)
        elif C == 'V':
            cur = (cur[0], (cur[1] if rel else 0) + num())
            line.append(cur)
        elif C == 'C':
            c1 = (ox + num(), oy + num()); c2 = (ox + num(), oy + num()); p1 = (ox + num(), oy + num())
            line += cubic(cur, c1, c2, p1)
            last_c2, cur = c2, p1
        elif C == 'S':
            c1 = (2 * cur[0] - last_c2[0], 2 * cur[1] - last_c2[1]) if last_c2 else cur
            c2 = (ox + num(), oy + num()); p1 = (ox + num(), oy + num())
            line += cubic(cur, c1, c2, p1)
            last_c2, cur = c2, p1
        elif C == 'A':
            rx, ry, phi, large, sweep = num(), num(), num(), num(), num()
            p1 = (ox + num(), oy + num())
            line += arc(cur, rx, ry, phi, int(large), int(sweep), p1)
            cur = p1
        else:
            sys.exit('icongen: path command %s not handled' % cmd)
        if C not in 'CS':
            last_c2 = None
    if len(line) > 1:
        lines.append(line)
    return lines


def render(d):
    """SIZE x SIZE, 0/1 per pixel."""
    big = SIZE * SS
    k = big / VIEW
    w = STROKE * k / 2
    img = Image.new('L', (big, big), 0)
    dr = ImageDraw.Draw(img)
    for line in polylines(d):
        pts = [(x * k, y * k) for x, y in line]
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            L = math.hypot(x1 - x0, y1 - y0)
            if L < 1e-6:                       # a dot: a square of the stroke
                dr.rectangle([x0 - w, y0 - w, x0 + w, y0 + w], fill=255)
                continue
            ux, uy = (x1 - x0) / L, (y1 - y0) / L
            nx, ny = -uy * w, ux * w
            ax, ay, bx, by = x0 - ux * w, y0 - uy * w, x1 + ux * w, y1 + uy * w   # square caps
            dr.polygon([(ax + nx, ay + ny), (bx + nx, by + ny), (bx - nx, by - ny), (ax - nx, ay - ny)], fill=255)
    small = img.resize((SIZE, SIZE), Image.BOX)
    return [[1 if small.getpixel((x, y)) >= 128 else 0 for x in range(SIZE)] for y in range(SIZE)]


def path_of(name):
    s = open(os.path.join(SRC, name + '.svg')).read()
    m = re.search(r'<path[^>]*\sd="([^"]+)"', s)
    if not m:
        sys.exit('icongen: %s.svg has no path' % name)
    return m.group(1)


def generate():
    bits = {n: render(path_of(n)) for n in ORDER}
    h = ['/* GrimoireVNA: the main menu\'s icons (FR-026). Generated by tools/icongen/icongen.py from',
         '   firmware/ui/icons/src/*.svg: do not edit. GPL v3 or later. */',
         '#ifndef ICONS_H', '#define ICONS_H', '', '#include <stdint.h>', '',
         '#define ICON_SIZE    %d          // pixels, square' % SIZE,
         '#define ICON_STRIDE  %d           // bytes a row, MSB first (gfx_bits)' % STRIDE, '',
         'typedef enum {']
    h += ['  ICON_%s,' % n.upper() for n in ORDER]
    h += ['  ICON_COUNT', '} icon_id_t;', '',
          'extern const uint8_t icons[ICON_COUNT][ICON_SIZE * ICON_STRIDE];', '', '#endif', '']
    c = ['/* GrimoireVNA: the main menu\'s icons (FR-026). Generated by tools/icongen/icongen.py from',
         '   firmware/ui/icons/src/*.svg: do not edit. GPL v3 or later. */',
         '#include "icons.h"', '',
         '// Part B (platform/h4.ld): each icon\'s rows, MSB first',
         'const uint8_t icons[ICON_COUNT][ICON_SIZE * ICON_STRIDE] = {']
    for n in ORDER:
        rows = []
        for r in bits[n]:
            b = bytearray(STRIDE)
            for x, v in enumerate(r):
                if v:
                    b[x >> 3] |= 0x80 >> (x & 7)
            rows.append(', '.join('0x%02X' % v for v in b))
        c.append('  [ICON_%s] = {' % n.upper())
        c += ['    %s,' % r for r in rows]
        c.append('  },')
    c += ['};', '']
    return '\n'.join(h), '\n'.join(c), bits


def main():
    ap = argparse.ArgumentParser(description='The main menu icons, SVG to 1-bit masks.')
    ap.add_argument('--check', action='store_true', help='fail if icons.c and icons.h are not up to date')
    ap.add_argument('--png', metavar='DIR', help='also write each icon as a PNG')
    a = ap.parse_args()
    h, c, bits = generate()
    ph, pc = os.path.join(OUT, 'icons.h'), os.path.join(OUT, 'icons.c')
    if a.check:
        ok = os.path.exists(ph) and os.path.exists(pc) and open(ph).read() == h and open(pc).read() == c
        print('icongen: %s' % ('up to date' if ok else 'icons.c/icons.h differ from the sources: run tools/icongen/icongen.py'))
        sys.exit(0 if ok else 1)
    open(ph, 'w').write(h)
    open(pc, 'w').write(c)
    if a.png:
        os.makedirs(a.png, exist_ok=True)
        for n, b in bits.items():
            im = Image.new('L', (SIZE, SIZE))
            im.putdata([255 if v else 0 for r in b for v in r])
            im.resize((SIZE * 8, SIZE * 8), Image.NEAREST).save(os.path.join(a.png, n + '.png'))
    print('icongen: %d icons, %d x %d, %d bytes -> %s' % (len(ORDER), SIZE, SIZE, len(ORDER) * SIZE * STRIDE, pc))


if __name__ == '__main__':
    main()
