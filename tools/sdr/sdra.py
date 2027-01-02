#!/usr/bin/env python3
# GrimoireVNA: SDRangel as the judge of what the modules send (owner, 2027-01-02). GPL v3 or later.
# What tools/sdr/emit.c wrote becomes an I/Q recording (SigMF); SDRangel, in an instance of its own without a window,
# plays it into one of its demodulators. Nothing of the user's own SDRangel settings is read or changed.
import json, os, subprocess, sys, time, urllib.error, urllib.request
import numpy as np

def iq(path, fs=48000, offset=0.0, snr_db=None, lead=0.5, tail=1.0, seed=1):
    """The steps as a signal at `offset` Hz in a recording of fs samples a second."""
    a = np.fromfile(path, dtype='<i4').reshape(-1, 2)
    rate = int(a[0, 1]); assert (a[:, 1] == rate).all()
    n = int(len(a) * fs / rate)
    at = np.minimum((np.arange(n) * rate / fs).astype(int), len(a) - 1)
    v = a[at, 0]; on = v != -2**31
    hz = np.where(on, v / 1000.0, 0) + offset
    x = np.exp(2j * np.pi * np.cumsum(hz) / fs) * on * 0.5
    x = np.concatenate([np.zeros(int(lead * fs)), x, np.zeros(int(tail * fs))])
    if snr_db is not None:            # in 2500 Hz, as the digital modes count it
        r = np.random.default_rng(seed); p = 0.25 / 10 ** (snr_db / 10) * fs / 2500
        x = x + np.sqrt(p / 2) * (r.standard_normal(len(x)) + 1j * r.standard_normal(len(x)))
    return x

def sigmf(x, base, fs=48000, f=0):
    m = max(1.0, np.abs(x).max() * 1.05); y = np.empty(2 * len(x), '<i2')
    y[0::2] = np.round(x.real / m * 32767); y[1::2] = np.round(x.imag / m * 32767)
    y.tofile(base + '.sigmf-data')
    json.dump({"global": {"core:datatype": "ci16_le", "core:sample_rate": fs, "core:version": "0.0.2", "core:sha512": __import__('hashlib').sha512(y.tobytes()).hexdigest()},
               "captures": [{"core:sample_start": 0, "core:frequency": f, "core:datetime": "2027-01-02T00:00:00Z"}], "annotations": []}, open(base + '.sigmf-meta', 'w'))
    return base                       # as SDRangel wants it: without the ending

def wave(x, path):
    """A complex recording as tools/sdr/hear.c takes it: the phase in turns, and the size."""
    size = np.abs(x); top = size.max(); turn = np.unwrap(np.angle(x)) / (2 * np.pi); turn[size < 1e-3 * top] = 0
    np.stack([turn, size / top], 1).astype('<f4').tofile(path)

class Sdrangel:
    def __init__(self, work, port=18091):
        self.url = f'http://127.0.0.1:{port}/sdrangel'; self.work = os.path.abspath(work); home = self.work + '/home'; os.makedirs(home, exist_ok=True)
        env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=home + '/.config', XDG_DATA_HOME=home + '/.local/share', QT_QPA_PLATFORM='offscreen')
        self.home = home; self.log = open(self.work + '/sdrangel.log', 'w')
        self.p = subprocess.Popen(['sdrangel', '--scratch', '-a', '127.0.0.1', '-p', str(port)], env=env, stdout=self.log, stderr=subprocess.STDOUT)
        for _ in range(60):
            try: self.call('GET', ''); return
            except Exception: time.sleep(1)
        raise RuntimeError('SDRangel did not answer')
    def call(self, how, path, body=None):
        r = urllib.request.Request(self.url + path, method=how, data=None if body is None else json.dumps(body).encode(), headers={'Content-Type': 'application/json'})
        try:
            with urllib.request.urlopen(r, timeout=20) as a: return json.loads(a.read() or b'{}')
        except urllib.error.HTTPError as e: raise RuntimeError(f'{how} {path}: {e.code} {e.read()[:300]}')
    def play(self, meta, channel, settings, seconds, at_slot=None, early=False):
        """A recording into one demodulator; at_slot: started as a slot of so many seconds of UTC begins;
        early: the demodulator set before there is a device (RTTYDemod of 7.25.1 ends the program otherwise)."""
        while self.call('GET', '')['devicesetlist']['devicesetcount']: self.call('DELETE', '/deviceset'); time.sleep(1)
        self.call('POST', '/deviceset?direction=0'); time.sleep(1.5)
        key = channel + 'Settings'
        def add():
            self.call('POST', '/deviceset/0/channel', {'channelType': channel, 'direction': 0}); time.sleep(1.5)
            self.call('PATCH', '/deviceset/0/channel/0/settings', {'channelType': channel, 'direction': 0, key: settings}); time.sleep(0.5)
        if early: add()
        self.call('PUT', '/deviceset/0/device', {'hwType': 'SigMFFileInput', 'direction': 0}); time.sleep(1.5)
        self.call('PATCH', '/deviceset/0/device/settings', {'deviceHwType': 'SigMFFileInput', 'direction': 0, 'sigMFFileInputSettings': {'fileName': meta, 'fullLoop': 0, 'trackLoop': 0}}); time.sleep(1)
        if not early: add()
        if at_slot: time.sleep(at_slot - time.time() % at_slot)
        self.call('POST', '/deviceset/0/device/run'); 
        time.sleep(seconds); rep = self.call('GET', '/deviceset/0/channel/0/report'); self.call('DELETE', '/deviceset/0/device/run')
        for k in ('logEnabled', 'logMessages'):   # closed, or the log is not on the disk yet
            if k in settings: self.call('PATCH', '/deviceset/0/channel/0/settings', {'channelType': channel, 'direction': 0, key: dict(settings, **{k: 0})}); time.sleep(0.7)
        return rep
    def record(self, channel, settings, seconds, fs=48000, action=None, later=()):
        """What one of its modulators sends, fs complex samples a second; later: more settings, one after another, while it runs."""
        while self.call('GET', '')['devicesetlist']['devicesetcount']: self.call('DELETE', '/deviceset'); time.sleep(1)
        name = self.work + '/' + channel
        self.call('POST', '/deviceset?direction=1'); time.sleep(1.5)
        self.call('PUT', '/deviceset/0/device', {'hwType': 'FileOutput', 'direction': 1}); time.sleep(1.5)
        self.call('PATCH', '/deviceset/0/device/settings', {'deviceHwType': 'FileOutput', 'direction': 1, 'fileOutputSettings': {'fileName': name + '.sdriq', 'sampleRate': fs, 'log2Interp': 0}}); time.sleep(1)
        self.call('POST', '/deviceset/0/channel', {'channelType': channel, 'direction': 1}); time.sleep(1.5)
        self.call('PATCH', '/deviceset/0/channel/0/settings', {'channelType': channel, 'direction': 1, channel + 'Settings': settings}); time.sleep(0.5)
        self.call('POST', '/deviceset/0/device/run'); time.sleep(1)
        for l in later: self.call('PATCH', '/deviceset/0/channel/0/settings', {'channelType': channel, 'direction': 1, channel + 'Settings': l}); time.sleep(0.5)
        if action: self.call('POST', '/deviceset/0/channel/0/actions', {'channelType': channel, 'direction': 1, channel + 'Actions': action})
        time.sleep(seconds); self.call('DELETE', '/deviceset/0/device/run'); time.sleep(1)
        made = sorted(f for f in os.listdir(self.work) if f.startswith(channel) and f.endswith('.sdriq'))
        raw = open(f'{self.work}/{made[-1]}', 'rb').read(); rate, _, _, bits = np.frombuffer(raw[:24], dtype=np.dtype([('r', '<u4'), ('f', '<u8'), ('t', '<u8'), ('b', '<u4')]))[0]
        assert rate == fs, rate
        x = np.frombuffer(raw[32:len(raw) // 16 * 16], dtype='<i2' if bits == 16 else '<i4').astype(float); x = x[:len(x) // 2 * 2]
        return (x[::2] + 1j * x[1::2]) / 2 ** (15 if bits == 16 else 23)
    def close(self):
        self.p.terminate()
        try: self.p.wait(10)
        except subprocess.TimeoutExpired: self.p.kill()
        self.log.close()
