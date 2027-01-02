#!/usr/bin/env python3
# GrimoireVNA: Meshtastic heard with the unit, decoded on the PC (owner, 2027-01-02). GPL v3 or later. To receive only.
#   tools/sdr/meshtastic_rx.py [--preset LongFast] [--freq HZ] [--key BASE64] [--file samples.i16] [--record samples.i16]
# An antenna for 868 MHz on PORT 2. Needs numpy, scipy, pyserial, and the packages meshtastic and cryptography for the text.
#   The codec takes 192,000 samples a second, so 96 kHz, and Meshtastic's channels are 250 kHz wide. The LO goes into the
# middle of the channel: what is above it and what is under it fall on each other. A rising chirp's mirror picture is a
# falling one, which turned against a chirp is spread out over all tones like noise, so the symbols still stand out; what is
# beyond 90 kHz either way is lost, a third. Real packets of a T1000-E are read so, down to some -75 dBm.
#   Who sends to whom is open. The text is encrypted with the channel's key; the key of the public channel is known to
# everybody and is tried first; another one only if you give it.
import argparse, base64, math, sys, time
from collections import deque
import numpy as np
from scipy.signal import firwin, resample_poly
PRESETS = {'ShortFast': (7, 250000), 'ShortSlow': (8, 250000), 'MediumFast': (9, 250000), 'MediumSlow': (10, 250000), 'LongFast': (11, 250000), 'LongModerate': (11, 125000), 'LongSlow': (12, 125000), 'ShortTurbo': (7, 500000), 'LongTurbo': (11, 500000)}   # Meshtastic's MeshRadio.h
EUROPE = {'LongModerate': 869587500, 'LongSlow': 869462500}   # the others 869.525 MHz; the Turbos are wider than that band: give --freq
FS = 192000
WORDS = [0x00, 0x17, 0x2D, 0x3A, 0x4E, 0x59, 0x63, 0x74, 0x8B, 0x9C, 0xA6, 0xB1, 0xC5, 0xD2, 0xE8, 0xFF]

def nibble(w, n):                     # the nearest code word's four bits, backwards
    def word(v): d = v >> 4; return d << 1 | bin(d).count('1') & 1 if n == 5 else v >> (8 - n)
    d = min(WORDS, key=lambda v: bin(w ^ word(v)).count('1')) >> 4
    return (d & 1) << 3 | (d & 2) << 1 | (d & 4) >> 1 | d >> 3
def words(sy, bits, n): return [nibble(sum((sy[i] >> (bits - 1 - (i - 1 - r) % bits) & 1) << (n - 1 - i) for i in range(n)), n) for r in range(bits)]

class Lora:
    """Folded samples in, packets out: lora_rx.h's way, for any spreading factor."""
    def __init__(self, sf, bw, rf, got):
        self.sf, self.bw, self.rf, self.got = sf, bw, rf, got; self.N = N = 1 << sf; self.ldro = N / bw > 0.016
        n = np.arange(N); self.n = n; self.down = np.exp(-2j * np.pi * (n * n / (2 * N) - n / 2)).astype(np.complex64)
        g = math.gcd(FS, bw); self.up, self.dn = bw // g, FS // g; self.tail = np.zeros(0); self.y = np.zeros(0, np.float32); self.raw = np.zeros(0); self.pos = 0.0; self.look()
    def look(self): self.state = 'look'; self.last = None; self.same = 0; self.cfo = 0.0; self.step = 1.0
    def feed(self, a):
        # To a value a chip, in pieces that overlap, so that the filter's ends do not show
        self.raw = np.concatenate([self.raw, a]); k = (len(self.raw) - 2 * 4 * self.dn) // self.dn * self.dn
        if k < self.dn * 8: return
        m = 4 * self.dn; r = resample_poly(self.raw[:k + 2 * m], self.up, self.dn); self.y = np.concatenate([self.y, r[4 * self.up:4 * self.up + k // self.dn * self.up].astype(np.float32)]); self.raw = self.raw[k:]
        while self.pos + self.N * 1.01 + 2 < len(self.y): self.symbol()
        cut = int(self.pos) - 4
        if cut > 1 << 16: self.y = self.y[cut:]; self.pos -= cut
    def tone(self):
        N = self.N; q = self.pos + self.n * self.step; i = q.astype(int); f = (q - i).astype(np.float32); s = self.y[i] * (1 - f) + self.y[i + 1] * f if f.any() else self.y[i]
        x = np.fft.fft(s * self.down * np.exp(-2j * np.pi * self.cfo / N * self.n).astype(np.complex64)); p = (x * x.conj()).real; at = int(p.argmax()); a, b, c = x[at - 1], x[at], x[(at + 1) % N]
        d = 2 * b - a - c; part = float(((a - c) / d).real) if abs(d) > 0 else 0.0; self.pos += N * self.step
        return at, p[at] / (p.sum() + 1e-9), max(-0.5, min(0.5, part)), math.sqrt(p[at]) / N
    def symbol(self):
        N = self.N; at, share, part, size = self.tone(); sg = (at + N // 2) % N - N // 2
        if self.state == 'look':
            self.same = self.same + 1 if self.last is not None and min((at - self.last) % N, (self.last - at) % N) <= 1 and share > 9 / N else 0; self.last = at
            if self.same >= 3: self.pos += (N - at) % N; self.state = 'sync'; self.ups = [part]; self.last = 0; self.count = 0; self.size = size
        elif self.state == 'sync':
            if abs(sg) <= 1: self.ups = (self.ups + [sg + part])[-6:]; self.size = size
            if abs(sg + 40) <= 2 and abs(self.last - 16) <= 2: self.state = 'down1'; return
            self.last = sg; self.count += 1
            if self.count > 24: self.look()
        elif self.state == 'down1': self.state = 'down2'
        elif self.state == 'down2':            # folded, a falling chirp's tone is the rising one's other way round
            u, d = float(np.mean(self.ups)), -(sg + part); cfo, late = (u + d) / 2, (u - d) / 2; self.cfo = cfo; self.ppm = cfo * self.bw / N / self.rf * 1e6; self.step = 1 - self.ppm * 1e-6
            self.pos += N / 4 - late; self.state = 'head'; self.sy = []
        else:
            head = self.state == 'head'; self.cfo += 0.1 * part; red = head or self.ldro
            v = (at - 1 + 2) % N >> 2 if red else (at - 1) % N; self.sy.append(v ^ v >> 1); n = 8 if head else 4 + self.cr
            if len(self.sy) < n: return
            nb = words(self.sy, self.sf - 2 if red else self.sf, n); self.sy = []
            if head:
                a, b, c = nb[:3]; x = a << 8 | b << 4 | c; chk = 0
                for row in (0xF00, 0x8E1, 0x49A, 0x257, 0x12F): chk = chk << 1 | bin(x & row).count('1') & 1
                self.len, self.cr, self.crc = a << 4 | b, c >> 1, c & 1
                if chk != ((nb[3] & 1) << 4 | nb[4]) or not 1 <= self.cr <= 4 or not self.len:
                    if chk == ((nb[3] & 1) << 4 | nb[4]) and self.cr in (5, 6, 7) and self.len: self.got(None, self)   # the long interleaver of newer chips: not read yet
                    self.look(); return
                self.nb = nb[5:]; self.state = 'body'; return
            self.nb += nb; total = self.len + 2 * self.crc
            if len(self.nb) < 2 * total: return
            by = bytearray(self.nb[2 * k] | self.nb[2 * k + 1] << 4 for k in range(total)); w = 0xFF
            for k in range(self.len): by[k] ^= w; w = (w << 1 | (w >> 7 ^ w >> 5 ^ w >> 4 ^ w >> 3) & 1) & 255
            r = 0
            for v in by[:max(0, self.len - 2)]:
                r ^= v << 8
                for _ in range(8): r = (r << 1 ^ 0x1021 if r & 0x8000 else r << 1) & 0xFFFF
            r ^= by[self.len - 1] ^ (by[self.len - 2] << 8 if self.len > 1 else 0); good = not self.crc or r == by[self.len] | by[self.len + 1] << 8
            self.got(bytes(by[:self.len]) if good else b'', self); self.look()

PUBLIC = bytes.fromhex('d4f1bb3a20290759f0bcffabcf4e6901')   # the key "AQ==" stands for, in every Meshtastic firmware
def opened(p, keys):
    """The text of a packet, with the first key that makes sense of it."""
    from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
    from meshtastic.protobuf import mesh_pb2, portnums_pb2, telemetry_pb2
    for k in keys:
        c = Cipher(algorithms.AES(k), modes.CTR(p[8:12] + bytes(4) + p[4:8] + bytes(4))).decryptor(); d = mesh_pb2.Data()
        try: d.ParseFromString(c.update(p[16:]))
        except Exception: continue
        if d.portnum not in portnums_pb2.PortNum.values() or not d.portnum: continue
        what = portnums_pb2.PortNum.Name(d.portnum)
        try:
            if d.portnum == 1: return f'text: {d.payload.decode(errors="replace")}'
            if d.portnum == 3: q = mesh_pb2.Position(); q.ParseFromString(d.payload); return f'position: {q.latitude_i / 1e7:.5f}, {q.longitude_i / 1e7:.5f}, {q.altitude} m'
            if d.portnum == 4: q = mesh_pb2.User(); q.ParseFromString(d.payload); return f'node: {q.long_name} ({q.short_name})'
            if d.portnum == 67: q = telemetry_pb2.Telemetry(); q.ParseFromString(d.payload); return 'telemetry: ' + ' '.join(str(q).split())
        except Exception: pass
        return f'{what}, {len(d.payload)} bytes'
    return 'encrypted'

def main():
    a = argparse.ArgumentParser(description='Meshtastic heard with the unit'); a.add_argument('--preset', default='LongFast', choices=PRESETS); a.add_argument('--freq', type=int, help='Hz; else where the preset is in Europe'); a.add_argument('--key', action='append', default=[], help='of a channel, base64')
    a.add_argument('--file'); a.add_argument('--record'); a.add_argument('--port'); a.add_argument('--seconds', type=float, default=0); a = a.parse_args(); sf, bw = PRESETS[a.preset]; a.freq = a.freq or EUROPE.get(a.preset, 869525000); lost = {125000: 3, 250000: 7.5, 500000: 14}[bw]
    keys = [PUBLIC] + [base64.b64decode(k) for k in a.key]; n_ok = [0, 0, 0]; h3 = 9.5 if a.freq > 290e6 else 0
    def got(p, l):
        when = time.strftime('%H:%M:%S'); db = 20 * math.log10(l.size * 2 / 32768 + 1e-9) + lost - 0.24 + h3   # lost: what the codec does not hear of the channel, simulated
        if p is None: n_ok[2] += 1; print(f'{when}  a packet of {l.len} bytes with the long interleaver, which is not read yet, {db:.0f} dBm, {l.ppm:+.1f} ppm', flush=True); return
        if not p or len(p) < 16: n_ok[1] += 1; print(f'{when}  damaged, {db:.0f} dBm', flush=True); return
        n_ok[0] += 1; to, fr, pid = (int.from_bytes(p[i:i + 4], 'little') for i in (0, 4, 8)); fl = p[12]; hops = (fl >> 5) - (fl & 7)
        print(f'{when}  !{fr:08x} to {"everybody" if to == 0xFFFFFFFF else f"!{to:08x}"}, {db:.0f} dBm, {l.ppm:+.1f} ppm, hops {max(0, hops)} of {fl >> 5}: {opened(p, keys)}', flush=True)
    rx = Lora(sf, bw, a.freq, got)
    if a.file:
        x = np.fromfile(a.file, '<i2').astype(np.float32); x = np.concatenate([x, np.zeros(FS // 2, np.float32)])
        for i in range(0, len(x), 19200): rx.feed(x[i:i + 19200])
    else:
        sys.path.insert(0, __file__.rsplit('/', 1)[0]); from bridge import Unit; import glob
        port = a.port or next(iter(glob.glob('/dev/serial/by-id/*NanoVNA*')), None)
        if not port: sys.exit('No unit found; give --port')
        u = Unit(port, 192000, 24); u.start(a.freq); print(f'Listening on {a.freq / 1e6:.4f} MHz, {a.preset}', flush=True); rec = open(a.record, 'wb') if a.record else None; part = b''; t0 = time.time()
        try:
            while not a.seconds or time.time() - t0 < a.seconds:
                part += u.read(); k = len(part) // 2 * 2
                if k < 19200: continue
                if rec: rec.write(part[:k])
                rx.feed(np.frombuffer(part[:k], '<i2').astype(np.float32)); part = part[k:]
        except KeyboardInterrupt: pass
        finally: print(f'{u.stop()} ms lost')
    print(f'{n_ok[0]} packets, {n_ok[1]} damaged, {n_ok[2]} with the long interleaver')
if __name__ == '__main__': main()
