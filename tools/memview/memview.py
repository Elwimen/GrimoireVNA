#!/usr/bin/env python3
# GrimoireVNA: the memory viewer. GPL v3 or later.
"""An interactive map of the firmware's memory, in the browser.

  memview.py [--build DIR] [--port 8765] [--no-browser] [--baseline DIR]

It reads the current build (firmware/build: map file, ELF, objects, .su files) and reads it again
whenever a new build finishes; the page follows by itself. After a rebuild it lists what grew and
shrank; --baseline compares with another build folder instead (a copy of firmware/build).
Needs pyelftools (tools/requirements.txt) and arm-none-eabi-objdump. Serves this computer only.
"""
import argparse
import json
import os
import re
import sys
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

try:
    from elftools.elf.elffile import ELFFile
    import analyze
except ImportError as e:
    sys.exit(f'{e}. Install the tools\' packages: pip install -r tools/requirements.txt')

HERE = os.path.dirname(os.path.abspath(__file__))
FW = os.path.abspath(os.path.join(HERE, '..', '..', 'firmware'))


class Build:
    def __init__(self, folder, baseline):
        self.folder, self.lock = folder, threading.Lock()
        self.sig, self.serial, self.body, self.model, self.error = None, 0, None, None, None
        self.before = self.sizes(analyze.analyze(baseline, FW)) if baseline else None
        self.fixed = bool(baseline)

    @staticmethod
    def sizes(m):
        r = {}
        for s in m['syms']:
            if s['k'] != 'pad':
                k = (s['file'], re.sub(r'\.\d+$', '', s['n']), s['k'], s['out'] if s['out'].startswith('.gvb_') else '')
                r[k] = r.get(k, 0) + s['z']
        return r

    def signature(self):
        try:
            v = [os.stat(os.path.join(self.folder, 'grimoire.' + e)) for e in ('elf', 'map')]
            return tuple((s.st_mtime_ns, s.st_size) for s in v)
        except OSError:
            return None

    def refresh(self):
        with self.lock:
            sig = self.signature()
            if sig is None:
                self.error = 'No finished build in ' + self.folder + '. Run make -C firmware.'
                return
            if sig == self.sig or time.time() - max(s[0] for s in sig) / 1e9 < 0.7:   # still being written
                return
            try:
                m = analyze.analyze(self.folder, FW)
            except Exception as e:                   # a build under way: the last good one stays
                self.error = f'Could not read this build ({type(e).__name__}: {e}). Showing the last good one.'
                return
            now, m['delta'] = self.sizes(m), []
            if self.before is not None:
                m['delta'] = sorted(([*k, self.before.get(k, 0), now.get(k, 0)] for k in set(now) | set(self.before)
                                     if self.before.get(k, 0) != now.get(k, 0)), key=lambda d: -abs(d[5] - d[4]))
            m['compared'] = self.before is not None
            if not self.fixed:
                self.before = now
            self.serial += 1
            m['serial'] = self.serial
            self.sig, self.model, self.error = sig, m, None
            self.body = json.dumps(m, separators=(',', ':')).encode()
            print(f"{time.strftime('%H:%M:%S')}  {m['version']}: {len(m['syms'])} symbols", flush=True)

    def bytes_of(self, i):
        s = self.model['syms'][i]
        with open(os.path.join(self.folder, 'grimoire.elf'), 'rb') as f:
            raw = analyze.image_bytes(ELFFile(f), s['a'], min(s['z'], 512)) if s['k'] in ('const', 'data', 'code') and s['out'] else None
        return dict(hex=raw.hex() if raw else None, of=s['z'])


class Handler(BaseHTTPRequestHandler):
    build = None

    def send(self, body, kind='application/json', code=200):
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.headers.get('Host', '').rsplit(':', 1)[0] not in ('127.0.0.1', 'localhost'):
            return self.send(b'{}', code=403)
        u, b = urlparse(self.path), self.build
        if u.path == '/':
            return self.send(open(os.path.join(HERE, 'page.html'), 'rb').read(), 'text/html; charset=utf-8')
        if u.path == '/api/state':
            b.refresh()
            return self.send(json.dumps(dict(serial=b.serial, error=b.error)).encode())
        if u.path == '/api/model' and b.body:
            return self.send(b.body)
        if u.path == '/api/bytes' and b.model:
            try:
                return self.send(json.dumps(b.bytes_of(int(parse_qs(u.query)['id'][0]))).encode())
            except (KeyError, ValueError, IndexError, OSError):
                pass
        self.send(b'{}', code=404)

    def log_message(self, *a):
        pass


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--build', default=os.path.join(FW, 'build'))
    a.add_argument('--baseline', help='a build folder to compare with')
    a.add_argument('--port', type=int, default=8765)
    a.add_argument('--no-browser', action='store_true')
    a = a.parse_args()
    Handler.build = Build(os.path.abspath(a.build), a.baseline and os.path.abspath(a.baseline))
    Handler.build.refresh()
    if Handler.build.error:
        print(Handler.build.error)
    srv = ThreadingHTTPServer(('127.0.0.1', a.port), Handler)
    url = f'http://127.0.0.1:{srv.server_port}/'
    print(f'Memory viewer: {url}  (Ctrl-C stops it)', flush=True)
    if not a.no_browser:
        webbrowser.open(url)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
