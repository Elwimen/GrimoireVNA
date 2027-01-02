#!/usr/bin/env python3
# GrimoireVNA: the sending modules judged by SDRangel's demodulators (owner, 2027-01-02). GPL v3 or later.
# And the receiving ones, given what its modulators send (hear.c): packet_in
#   tools/sdr/check.py [packet] [ft8] [packet_in]   all of them without a name; prints what was read; exit 1 if one was not
# Needs sdrangel and numpy. Not a part of CI. Takes about a minute for each: FT8 waits for its slot.
import glob, os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sdra import *
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

def emit(work, module, init, setup, more=()):
    exe, out = f'{work}/{module}', f'{work}/{module}.i32'
    subprocess.run(['cc', '-O2', '-w', f'-I{ROOT}/modules', f'-I{ROOT}/third_party/ft8_lib', f'-DMODULE="{ROOT}/modules/{module}.c"', f'-DINIT={init}', f'-DSETUP={setup}',
                    '-o', exe, f'{ROOT}/tools/sdr/emit.c', *[f'{ROOT}/{m}' for m in more], '-lm'], check=True)
    subprocess.run([exe, out], check=True)
    return out

def packet(s, work):
    f = emit(work, 'packet', 'packet_header_init', 'strcpy(text_, "GRIMOIREVNA TEST");'); log = work + '/packet.csv'
    s.play(sigmf(iq(f, snr_db=25), work + '/packet', 48000, 144800000), 'PacketDemod', {'logFilename': log, 'logEnabled': 1}, 6)
    got = open(log).read(); print(got.splitlines()[1] if got.count('\n') > 1 else '(nothing)')
    return '"SP9ABC-9","APZGRM"' in got and '!5003.75N/01957.50E-GRIMOIREVNA TEST' in got

def ft8(s, work):
    f = emit(work, 'digital', 'digital_header_init', 'key2();', ['third_party/ft8_lib/ft8_tx.c'])
    x = iq(f, offset=1500, lead=0, tail=0); n = 15 * 48000; r = np.random.default_rng(2); p = 0.25 / 10 ** (-15 / 10) * 48000 / 2500   # -15 dB in 2500 Hz
    y = np.sqrt(p / 2) * (r.standard_normal(n) + 1j * r.standard_normal(n)); y[:min(n, len(x))] += x[:n]
    s.play(sigmf(y, work + '/ft8', 48000, 14074000), 'FT8Demod', {'logMessages': 1}, 33, at_slot=15)
    got = ''.join(open(g).read() for g in glob.glob(s.home + '/.local/share/f4exb/SDRangel/ft8/logs/*.txt')); print(got.strip() or '(nothing)')
    return 'CQ SP9ABC JO90' in got

def hear(work, module, start, x, fs, hz, dbm, setup='', more=()):
    exe = f'{work}/hear_{module}'; wave(x, exe + '.f32')
    subprocess.run(['cc', '-O2', '-w', f'-I{ROOT}/modules', f'-I{ROOT}/firmware/measure', f'-I{ROOT}/firmware/analysis', f'-DMODULE="{ROOT}/modules/{module}.c"', f'-DINIT={module}_header_init', f'-DSETUP={setup}', f'-DSTART={start}',
                    '-o', exe, f'{ROOT}/tools/sdr/hear.c', *[f'{ROOT}/{m}' for m in more], '-lm'], check=True)
    return subprocess.run([exe, exe + '.f32', str(fs), str(hz), str(dbm)], check=True, capture_output=True, text=True, errors='replace').stdout.strip()

def packet_in(s, work):
    x = s.record('PacketMod', {'callsign': 'SP9ABC-7', 'to': 'APRS', 'via': 'WIDE2-2', 'data': '>OUT OF SDRANGEL', 'modulateWhileRamping': 1, 'repeat': 0}, 3, action={'tx': 1})
    ok = True
    for dbm in (-30, -60, -75):
        got = hear(work, 'packet', 'key2();', x, 48000, 144800000, dbm); print(f'  {dbm} dBm: {got}'); ok &= 'SP9ABC-7>APRS,WIDE2-2:>OUT OF SDRANGEL' in got
    return ok

ALL = {'packet': packet, 'ft8': ft8, 'packet_in': packet_in}
def main():
    names = sys.argv[1:] or list(ALL); bad = 0
    with tempfile.TemporaryDirectory() as work:
        s = Sdrangel(work)
        try:
            for n in names:
                ok = ALL[n](s, work); bad += not ok; print(f'{n}: {"read" if ok else "NOT READ"}', flush=True)
        finally: s.close()
    print('ALL READ' if not bad else 'FAILED'); return bad != 0
if __name__ == '__main__': sys.exit(main())
