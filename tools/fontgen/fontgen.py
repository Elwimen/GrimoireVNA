#!/usr/bin/env python3
# Modified for GrimoireVNA: moved from DipStick tools/dtfont.py (DT-2.0 test 7 + overlay-poc ae8c9b8);
# variable TTFs with weight and optical size per font, Unicode ranges, subsetting from the text
# table plus the accented Latin letters, characters a font lacks taken from Inter (T028).
# See CREDITS.md. GPL v3 or later.
"""Convert the GrimoireVNA typefaces into compact anti-aliased (2-bit) bitmap fonts.

Input:  third_party/fonts/*.ttf (variable fonts, SIL OFL 1.1), firmware/ui/text/en.txt
Output: <out>/fonts.c and <out>/fonts.h, in the format of firmware/ui/font.h (font_t)

  tools/fontgen/fontgen.py --out DIR      write the fonts there and report their sizes
  tools/fontgen/fontgen.py --fallback     write the fallback fonts into the image's sources,
                                          firmware/ui/fonts/fallback.c and .h (research R18)
  tools/fontgen/fontgen.py --fallback --check   fail if those are not what the tool makes

Each font holds the characters its role needs (research R7, R17):
  text    printable ASCII, every character the text table uses, the accented Latin letters of
          Western European languages, and the symbols the screens draw;
  number  digits, signs and the units shown with numbers;
  keypad  the keypad's keys;
  digits  the big readout's digits only.
A character the font's own TTF lacks is taken from Inter at the same size and weight, on the
same baseline (Bricolage Grotesque has no Omega, JetBrains Mono no check mark).
The bitmaps are a modified version of the fonts: per the OFL, they are not given the fonts' names.
"""
import argparse
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'textgen'))
import textgen  # noqa: E402

TTF = {
    'bricolage': os.path.join(ROOT, 'third_party', 'fonts', 'BricolageGrotesque-VF.ttf'),
    'inter':     os.path.join(ROOT, 'third_party', 'fonts', 'Inter-VF.ttf'),
    'mono':      os.path.join(ROOT, 'third_party', 'fonts', 'JetBrainsMono-VF.ttf'),
}
FALLBACK = 'inter'

ASCII = ''.join(chr(c) for c in range(0x20, 0x7F))
ACCENTS = ''.join(chr(c) for c in range(0xC0, 0x100)) + '\u0152\u0153\u0178'   # Latin-1 letters, Œ œ Ÿ
SYMBOLS = 'Ω·−–°µ×›◀▶▲▼✓⌫'
NUMBER = ' +-−.,:/%0123456789MHzkdBjΩ°⌫ENTR'   # numbers with their units, and the keypad's keys
DIGITS = ' -.0123456789>'   # > for an SWR beyond the scale (>99)

# name, typeface, weight, pixel size, character set (each font is packed or run-length coded,
# whichever is smaller). The ten sizes of the approved designs (research R7); their order is the
# role number in a font file, so a new size goes at the end.
FONTS = [
    ('font_title_14', 'bricolage', 700, 14, 'text'),     # titles, help headings, banners
    ('font_title_20', 'bricolage', 700, 20, 'text'),     # instructions (calibration steps)
    ('font_text_11',  'inter',     400, 11, 'text'),     # notes
    ('font_text_13',  'inter',     400, 13, 'text'),     # body text, list rows
    ('font_text_13b', 'inter',     600, 13, 'text'),     # hints, list names
    ('font_mono_10',  'mono',      400, 10, 'text'),     # labels, small values
    ('font_mono_11b', 'mono',      700, 11, 'text'),     # keys, section headings, badges
    ('font_mono_13',  'mono',      400, 13, 'text'),     # values
    ('font_mono_26',  'mono',      500, 26, 'number'),   # frequency, keypad, best seen
    ('font_mono_72',  'mono',      500, 72, 'digits'),   # the big SWR readout
]


# The image's own fonts, for the screens that must work without a card (research R18): printable
# ASCII and the symbols the screens draw, nothing from the text table's other characters.
FALLBACK_FONTS = [
    ('font_fallback_title', 'bricolage', 700, 14, 'ascii'),
    ('font_fallback_text',  'inter',     400, 13, 'ascii'),
]
FALLBACK_DIR = os.path.join(ROOT, 'firmware', 'ui', 'fonts')


def charset(kind, used, letters=''):
    if kind == 'ascii':
        return sorted(set(ord(c) for c in ASCII + SYMBOLS))
    if kind == 'text':
        s = ASCII + used + letters + SYMBOLS        # a language's letters only in its own font file (R18)
    else:
        s = {'number': NUMBER, 'digits': DIGITS}[kind]
    return sorted(set(ord(c) for c in s if c >= ' '))


def load(face, weight, size):
    font = ImageFont.truetype(TTF[face], size)
    values = []
    for axis in font.get_variation_axes():
        name = axis['name'].decode() if isinstance(axis['name'], bytes) else axis['name']
        want = {'Weight': weight, 'Optical size': size, 'Width': 100}.get(name, axis['default'])
        values.append(max(axis['minimum'], min(axis['maximum'], want)))
    if values:
        font.set_variation_by_axes(values)
    return font


def cmap_of(face):
    from fontTools.ttLib import TTFont
    return TTFont(TTF[face]).getBestCmap()


def rle_encode(px):
    # byte = coverage << 6 | (run length - 1), runs of 1..64
    out, i = bytearray(), 0
    while i < len(px):
        v, n = px[i], 1
        while i + n < len(px) and px[i + n] == v and n < 64:
            n += 1
        out.append((v << 6) | (n - 1))
        i += n
    return out


def ranges_of(codes):
    out, start = [], 0
    for i in range(1, len(codes) + 1):
        if i == len(codes) or codes[i] != codes[i - 1] + 1:
            out.append((codes[start], codes[i - 1], start))
            start = i
    return out


def render_font(name, face, weight, size, kind, used, cmaps, letters=''):
    main = load(face, weight, size)
    fall = load(FALLBACK, weight, size)
    asc, desc = main.getmetrics()
    codes = [c for c in charset(kind, used, letters) if c in cmaps[face] or c in cmaps[FALLBACK]]
    missing = [c for c in charset(kind, used, letters) if c not in codes]
    shapes, borrowed = [], []
    for code in codes:
        ch = chr(code)
        font = main if code in cmaps[face] else fall
        if font is fall:
            borrowed.append(ch)
        shift = asc - font.getmetrics()[0] if font is fall else 0   # same baseline as the main font
        adv = int(round(font.getlength(ch)))
        bbox = font.getbbox(ch)
        w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
        if ch == ' ' or w <= 0 or h <= 0:
            shapes.append((0, 0, 0, 0, adv, []))
            continue
        img = Image.new('L', (w, h), 0)
        ImageDraw.Draw(img).text((-bbox[0], -bbox[1]), ch, font=font, fill=255)
        px = img.load()
        nib = [min(3, int(px[x, y] * 3 / 255 + 0.5)) for y in range(h) for x in range(w)]   # 2-bit coverage
        shapes.append((w, h, bbox[0], bbox[1] + shift, adv, nib))

    def pack(rle):
        glyphs, data = [], bytearray()
        for w, h, xo, yo, adv, nib in shapes:
            off = len(data)
            if nib and rle:
                data += rle_encode(nib)
            elif nib:
                for i in range(0, len(nib), 4):
                    q = nib[i:i + 4] + [0] * (4 - len(nib[i:i + 4]))
                    data.append((q[0] << 6) | (q[1] << 4) | (q[2] << 2) | q[3])
            glyphs.append((off, w, h, xo, yo, adv))
        return glyphs, data
    raw, coded = pack(False), pack(True)
    rle = len(coded[1]) < len(raw[1])
    glyphs, data = coded if rle else raw
    if len(data) > 0xFFFF:
        sys.exit('fontgen: %s has %d bytes of bitmaps, more than a glyph offset can reach (64 KB)' % (name, len(data)))
    return dict(name=name, face=face, weight=weight, size=size, rle=rle, codes=codes, glyphs=glyphs,
                data=data, ranges=ranges_of(codes), height=asc + desc, ascent=asc,
                borrowed=borrowed, missing=missing)


def label(code):
    return chr(code) if 0x20 < code < 0x7F and chr(code) != '\\' else 'U+%04X' % code


def emit(fonts, out, base='fonts', check=False):
    h = ['/* Generated by tools/fontgen/fontgen.py: do not edit. */',
         '// Bitmaps made from Bricolage Grotesque, Inter and JetBrains Mono (SIL OFL 1.1, see',
         '// third_party/fonts). They are converted bitmaps, not the original fonts.',
         '#ifndef FONTS_H', '#define FONTS_H', '', '#include "font.h"', '']
    h[3:5] = ['#ifndef %s_H' % base.upper(), '#define %s_H' % base.upper()]
    c = ['/* Generated by tools/fontgen/fontgen.py: do not edit. See %s.h for the licence note. */' % base,
         '#include "%s.h"' % base, '']
    total = 0
    for f in fonts:
        n = f['name']
        h.append('extern const font_t %s;   // %s %d %dpx, line %d' % (n, f['face'], f['weight'], f['size'], f['height']))
        c.append('static const font_glyph_t %s_g[%d] = {' % (n, len(f['glyphs'])))
        for code, (off, w, hh, xo, yo, adv) in zip(f['codes'], f['glyphs']):
            c.append('  {%5d,%3d,%3d,%3d,%3d,%3d}, // %s' % (off, w, hh, xo, yo, adv, label(code)))
        c.append('};')
        c.append('static const font_range_t %s_r[%d] = {' % (n, len(f['ranges'])))
        c += ['  {0x%04X, 0x%04X, %d},' % r for r in f['ranges']]
        c.append('};')
        d = f['data']
        c.append('static const uint8_t %s_b[%d] = {' % (n, max(1, len(d))))
        for i in range(0, len(d), 24):
            c.append('  ' + ','.join('0x%02x' % b for b in d[i:i + 24]) + ',')
        if not d:
            c.append('  0')
        c.append('};')
        c.append('const font_t %s = { %s_g, %s_b, %s_r, %d, %d, %d, %d };' % (
            n, n, n, n, len(f['ranges']), f['height'], f['ascent'], 1 if f['rle'] else 0))
        c.append('')
        size = len(d) + 8 * len(f['glyphs']) + 6 * len(f['ranges'])
        total += size
        note = ''
        if f['borrowed']:
            note += '  from Inter: ' + ''.join(f['borrowed'])
        if f['missing']:
            note += '  none has: ' + ''.join(chr(x) for x in f['missing'])
        print('%-14s %s %-9s %3d %2dpx  glyphs %3d  ranges %2d  %6.1f KB%s' % (
            n, 'rle' if f['rle'] else 'raw', f['face'], f['weight'], f['size'], len(f['glyphs']),
            len(f['ranges']), size / 1024, note), file=sys.stderr)
    print('total %.1f KB' % (total / 1024), file=sys.stderr)
    h += ['', '#endif', '']
    files = {os.path.join(out, base + '.c'): '\n'.join(c) + '\n', os.path.join(out, base + '.h'): '\n'.join(h)}
    if check:
        stale = [p for p, t in files.items() if not os.path.exists(p) or open(p, encoding='utf-8').read() != t]
        if stale:
            sys.exit('fontgen: out of date, run tools/fontgen/fontgen.py --fallback: ' + ', '.join(os.path.relpath(p, ROOT) for p in stale))
        print('fontgen: %s up to date' % base, file=sys.stderr)
        return total
    os.makedirs(out, exist_ok=True)
    for p, t in files.items():
        with open(p, 'w', encoding='utf-8') as f:
            f.write(t)
    return total


# A font file (data-model.md "Font file and installed fonts", storage-format.md "Font file"):
#   header (32 bytes):  magic 'GVF1', format 1 (u16), text-table version (u16), language code
#                       (4 ASCII, zero-padded), file size (u32), CRC-32 of the file with this field
#                       0 (u32), font count (u16), 10 bytes zero
#   directory:          per font (24 bytes): role (u8), height, ascent, rle (u8 each), nranges,
#                       nglyphs (u16 each), offsets of ranges, glyphs, bits from the file start
#                       (u32 each), 4 bytes zero
#   data:               each font's ranges (font_range_t, 6 bytes), glyphs (font_glyph_t, 8 bytes),
#                       bits, each part 4-byte aligned
# Little-endian, laid out as ui/font.h's structs, so the firmware points into the installed copy.
import struct
import zlib


def pack(fonts, path, code, table_version):
    head, dirs, data = 32, 24 * len(fonts), bytearray()
    base = head + dirs
    entries = []
    def put(blob):
        while (base + len(data)) % 4:
            data.append(0)
        off = base + len(data)
        data.extend(blob)
        return off
    for role, f in enumerate(fonts):
        rg = b''.join(struct.pack('<HHH', a, b, g) for a, b, g in f['ranges'])
        gl = b''.join(struct.pack('<HBBbbBx', off, w, h, xo, yo, adv) for off, w, h, xo, yo, adv in f['glyphs'])
        entries.append((role, f['height'], f['ascent'], 1 if f['rle'] else 0, len(f['ranges']), len(f['glyphs']),
                        put(rg), put(gl), put(bytes(f['data']))))
    size = base + len(data)
    directory = b''.join(struct.pack('<BBBBHHIII4x', *e) for e in entries)
    code_b = code.encode('ascii')[:4].ljust(4, b'\0')
    header = struct.pack('<4sHH4sII H10x', b'GVF1', 1, table_version, code_b, size, 0, len(fonts))
    blob = bytearray(header + directory + data)
    struct.pack_into('<I', blob, 16, zlib.crc32(bytes(blob)) & 0xFFFFFFFF)
    with open(path, 'wb') as fh:
        fh.write(blob)
    print('fontgen: %s, %d fonts, %.1f KB' % (path, len(fonts), size / 1024), file=sys.stderr)
    return size


def main():
    ap = argparse.ArgumentParser(description='Generate the bitmap fonts.')
    ap.add_argument('--out', help='folder for fonts.c and fonts.h (the full set)')
    ap.add_argument('--fallback', action='store_true', help='write the fallback fonts into firmware/ui/fonts')
    ap.add_argument('--check', action='store_true', help='with --fallback: only check they are up to date')
    ap.add_argument('--pack', metavar='FILE', help='write the full set as a font file (BASE.GVF, or <CODE>.GVF)')
    ap.add_argument('--code', default='EN', help='with --pack: the language code (default EN)')
    ap.add_argument('--letters', default='', help="with --pack or --out: a language's extra letters, e.g. 'ÄÖÜäöüß'")
    a = ap.parse_args()
    if not a.out and not a.fallback and not a.pack:
        ap.error('give --out DIR, --pack FILE or --fallback')
    _, entries = textgen.parse(textgen.SRC)
    entries = entries + textgen.parse_help()
    used = ''.join(sorted(set(''.join(t for _, t in entries))))
    cmaps = {face: cmap_of(face) for face in TTF}
    if a.fallback:
        emit([render_font(*f, used=used, cmaps=cmaps) for f in FALLBACK_FONTS], FALLBACK_DIR, 'fallback', a.check)
    if a.out or a.pack:
        fonts = [render_font(*f, used=used, cmaps=cmaps, letters=a.letters) for f in FONTS]
        if a.out:
            emit(fonts, a.out)
        if a.pack:
            header, _ = textgen.parse(textgen.SRC)
            pack(fonts, a.pack, a.code, int(header['version']))


if __name__ == '__main__':
    main()
