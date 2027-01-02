#!/usr/bin/env python3
# GrimoireVNA: the unit as a receiver for SDRangel (owner, 2027-01-02). GPL v3 or later.
#   tools/sdr/bridge.py [HZ] [--rate 96000] [--gain 24] [--port /dev/ttyACM0] [--listen 127.0.0.1:1234]
# Then in SDRangel: add a receiver "RemoteTCPInput", address 127.0.0.1, port 1234, "Override remote settings" off, start. Its frequency tunes the unit,
# 20 kHz to 869.9 MHz (from 290 MHz on through the LO's 3rd harmonic). PORT 2 listens: no more than 0 dBm into it.
#   The unit sends 16-bit pairs over USB (its command gv_iq, firmware/measure/receiver.h); this hands them on in SDRangel's
# own network format. One mixer: what is as far on the other side of the LO is heard too, and nothing filters before it.
import argparse, glob, select, socket, struct, sys, time
import serial

def metadata(hz, rate):
    """SDRangel's greeting (sdrbase/util/remotetcpprotocol.h): plain I/Q of 16 bits, to be controlled from there."""
    m = bytearray(128); m[:4] = b'SDRA'
    struct.pack_into('>I', m, 4, 0); struct.pack_into('>Q', m, 8, hz); struct.pack_into('>I', m, 20, 1 << 6)
    struct.pack_into('>I', m, 24, rate); struct.pack_into('>I', m, 40, rate); struct.pack_into('>I', m, 52, rate)
    struct.pack_into('>I', m, 56, 16); struct.pack_into('>I', m, 60, 1)
    return bytes(m)

class Unit:
    def __init__(self, port, rate, gain): self.s = serial.Serial(port, timeout=1, write_timeout=2); self.rate, self.gain = rate, gain; self.on = False
    def start(self, hz):
        self.s.write(b'\r'); time.sleep(0.3); self.s.reset_input_buffer()
        self.s.write(b'gv_iq %d %d %d\r' % (hz, self.rate, self.gain)); got = b''; end = time.time() + 3
        while b'iq %d\r\n' % self.rate not in got:
            c = self.s.read(1); got += c
            if b'usage' in got or time.time() > end: raise SystemExit('The unit does not stream: ' + (got + self.s.read(200)).decode(errors='replace').strip())
        self.on = True
    def tune(self, hz): self.s.write(b'%d\n' % hz)
    def read(self): return self.s.read(max(4, min(self.s.in_waiting, 65536)))
    def stop(self):
        """How many milliseconds the unit could not get rid of."""
        if not self.on: return None
        self.on = False; self.s.write(b'q'); got = b''; end = time.time() + 2
        while time.time() < end and b'ch> ' not in got[-20:]: got += self.s.read(max(1, self.s.in_waiting))
        i = got.rfind(b'lost '); return int(got[i + 5:].split()[0]) if i >= 0 else None

def serve(unit, hz, listen):
    host, port = listen.rsplit(':', 1); srv = socket.create_server((host, int(port))); print(f'Waiting for SDRangel on {listen}', flush=True)
    while True:
        c, who = srv.accept(); print('Connected', who[0], flush=True); c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        c.sendall(metadata(hz, unit.rate)); unit.start(hz); cmd = b''; part = b''; n = 0; t0 = time.time()
        try:
            while True:
                if select.select([c], [], [], 0)[0]:
                    d = c.recv(4096)
                    if not d: break
                    cmd += d
                    while len(cmd) >= 5:                     # a command: what, and 32 bits
                        what, v = cmd[0], struct.unpack('>I', cmd[1:5])[0]; cmd = cmd[5:]
                        if what == 1 and 20000 <= v <= 869900000 and v != hz: hz = v; unit.tune(hz); print(f'{hz / 1e6:.6f} MHz', flush=True)
                        elif what == 0xC6 and v != 16: print('SDRangel wants another sample size: switch "Override remote settings" off in its RemoteTCPInput', flush=True)
                part += unit.read(); k = len(part) // 4 * 4; c.sendall(part[:k]); part = part[k:]; n += k
        except (ConnectionError, BrokenPipeError): pass
        finally:
            lost = unit.stop(); c.close(); print(f'Gone after {time.time() - t0:.0f} s, {n // 4} pairs, {lost} ms lost', flush=True)

def main():
    a = argparse.ArgumentParser(description='The unit as a receiver for SDRangel'); a.add_argument('hz', nargs='?', type=int, default=7100000); a.add_argument('--rate', type=int, default=96000, choices=(96000, 48000, 24000, 12000, 6000))
    a.add_argument('--gain', type=int, default=24, help='the codec\'s, in half dB'); a.add_argument('--port'); a.add_argument('--listen', default='127.0.0.1:1234'); a = a.parse_args()
    port = a.port or next(iter(glob.glob('/dev/serial/by-id/*NanoVNA*')), None)
    if not port: sys.exit('No unit found; give --port')
    unit = Unit(port, a.rate, a.gain)
    try: serve(unit, a.hz, a.listen)
    except KeyboardInterrupt: unit.stop()
if __name__ == '__main__': main()
