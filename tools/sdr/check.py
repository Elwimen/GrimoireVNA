#!/usr/bin/env python3
# GrimoireVNA: the sending modules judged by SDRangel's demodulators (owner, 2027-01-02). GPL v3 or later.
# And the receiving ones, given what its modulators send (hear.c): packet_in, rtty_in, mesh_in
#   tools/sdr/check.py [packet] [ft8] [rtty] [pager] [packet_in] [rtty_in] [mesh_in]   all of them without a name; prints what was read; exit 1 if one was not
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

def by_udp(s, channel, settings, rec, seconds):
    """RTTYDemod and PagerDemod of SDRangel 7.25.1 end it when given a log, or any setting once there is a device: so this way."""
    import socket
    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.bind(('127.0.0.1', 9999)); u.settimeout(0.5); got = b''
    s.play(rec, channel, dict(settings, udpEnabled=1), seconds, early=True)
    try:
        while True: got += u.recv(2000)
    except socket.timeout: u.close()
    print(got); return got

def rtty(s, work):
    f = emit(work, 'siggen', 'siggen_header_init', 'freq = 14080000; mod_ = M_RTTY; strcpy(words, "CQ DE SP9ABC 599 TEST");')
    return b'CQ DE SP9ABC 599 TEST' in by_udp(s, 'RTTYDemod', {}, sigmf(iq(f, snr_db=10, lead=1), work + '/rtty', 48000, 14080000), 11)

def pager(s, work):
    ok = True
    for i, baud in enumerate((512, 1200, 2400)):
        f = emit(work, 'siggen', 'siggen_header_init', f'freq = 109750000; mod_ = M_PAGER; baud_p = {i}; strcpy(words, "GRIMOIREVNA {baud} TEST");')
        got = by_udp(s, 'PagerDemod', {'baud': baud}, sigmf(iq(f, snr_db=30), f'{work}/pager{baud}', 48000, 109750000), 6)
        ok &= b'1234567' in got and f'GRIMOIREVNA {baud} TEST'.encode() in got
    return ok

def hear(work, module, start, x, fs, hz, dbm, setup='', more=(), flags=()):
    exe = f'{work}/hear_{module}'; wave(x, exe + '.f32')
    subprocess.run(['cc', '-O2', '-w', *flags, f'-I{ROOT}/modules', f'-I{ROOT}/firmware/measure', f'-I{ROOT}/firmware/analysis', f'-DMODULE="{ROOT}/modules/{module}.c"', f'-DINIT={module}_header_init', f'-DSETUP={setup}', f'-DSTART={start}',
                    '-o', exe, f'{ROOT}/tools/sdr/hear.c', *[f'{ROOT}/{m}' for m in more], '-lm'], check=True)
    return subprocess.run([exe, exe + '.f32', str(fs), str(hz), str(dbm)], check=True, capture_output=True, text=True, errors='replace').stdout.strip()

def packet_in(s, work):
    x = s.record('PacketMod', {'callsign': 'SP9ABC-7', 'to': 'APRS', 'via': 'WIDE2-2', 'data': '>OUT OF SDRANGEL', 'modulateWhileRamping': 1, 'repeat': 0}, 3, action={'tx': 1})
    ok = True
    for dbm in (-30, -60, -75):
        got = hear(work, 'packet', 'key2();', x, 48000, 144800000, dbm); print(f'  {dbm} dBm: {got}'); ok &= 'SP9ABC-7>APRS,WIDE2-2:>OUT OF SDRANGEL' in got
    return ok

def rtty_in(s, work):
    x = s.record('RTTYMod', {'text': 'CQ DE SP9ABC OUT OF SDRANGEL 599', 'repeat': 0}, 9, action={'tx': 1}); ok = True
    for dbm in (-40, -85):
        got = hear(work, 'textrx', 'action();', x, 48000, 14085300, dbm, 'mode = M_RTTY; low = LOW;'.replace('LOW', '0')); print(f'  {dbm} dBm: {got}'); ok &= 'CQ DE SP9ABC OUT OF SDRANGEL 599' in got
    return ok

def mesh_in(s, work):                          # LoRa's coding, by ChirpChatMod: its header is a radio's only with DE 2, so the text comes with six bits a symbol too
    ok = True; text = 'GRIMOIRE OUT OF SDRANGEL'
    for cr in (1, 2, 3, 4):                     # (it takes a changed setting only; index 18: 62.5 kHz)
        x = s.record('ChirpChatMod', {'bandwidthIndex': 18, 'spreadFactor': 8, 'codingScheme': 0, 'preambleChirps': 16, 'syncWord': 0x12, 'deBits': 2, 'hasHeader': 0, 'hasCRC': 0, 'nbParityBits': cr % 4 + 1, 'messageType': 0}, 2, fs=192000,
                     later=({'hasHeader': 1, 'hasCRC': 1, 'nbParityBits': cr}, {'messageType': 9, 'textMessage': text}))
        for dbm in (-40, -72):
            got = hear(work, 'mesh', 'action();', x, 192000, 869618000 + 3000, dbm, flags=('-DL_BITS=6',)); print(f'  4/{4 + cr}, {dbm} dBm: {got[:150]}'); ok &= text.encode().hex().upper() in got
    return ok

ALL = {'packet': packet, 'ft8': ft8, 'rtty': rtty, 'pager': pager, 'packet_in': packet_in, 'rtty_in': rtty_in, 'mesh_in': mesh_in}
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
