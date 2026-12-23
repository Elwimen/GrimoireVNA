#!/usr/bin/env python3
# GrimoireVNA: checks the memory viewer's analysis against the build itself. GPL v3 or later.
"""check.py [build folder]: every region adds up to its ELF sections with no byte counted twice, every
direct call in the disassembly is in the call graph, and no call through a pointer lacks a rule."""
import bisect
import os
import re
import subprocess
import sys

from elftools.elf.elffile import ELFFile

import analyze

fw = os.path.abspath(os.path.join(analyze.HERE, '..', '..', 'firmware'))
build = sys.argv[1] if len(sys.argv) > 1 else os.path.join(fw, 'build')
m = analyze.analyze(build, fw)
S, fails = m['syms'], 0


def check(ok, text):
    global fails
    fails += not ok
    print('  ok   ' if ok else '  FAIL ', text)


elf = ELFFile(open(os.path.join(build, 'grimoire.elf'), 'rb'))
size = {s.name: s['sh_size'] for s in elf.iter_sections() if s['sh_flags'] & 2}
got = {}
for s in S:
    got[s['out']] = got.get(s['out'], 0) + s['z']
bad = {n: (z, got.get(n, 0)) for n, z in size.items() if z and n not in ('.heap',) and abs(z - got.get(n, 0)) > 8}
check(not bad, f'every section adds up (up to 8 bytes of alignment at its end) {bad or ""}')
for r in m['regions']:
    for ids in [v['ids'] for v in r['views']] if r['views'] else [r['ids']]:
        v = sorted((S[i]['a'], S[i]['z'], S[i]['n']) for i in ids)
        twice = [(a[2], b[2]) for a, b in zip(v, v[1:]) if a[0] + a[1] > b[0]]
        check(not twice and v[-1][0] + v[-1][1] <= r['a'] + r['z'], f"{r['name']}: no byte counted twice, nothing past its end {twice[:3] or ''}")

code = sorted((s['a'], s['z'], s['id']) for s in S if s['fn'])
def at(a):
    k = bisect.bisect_right(code, (a, 1 << 30, 0)) - 1
    return code[k][2] if k >= 0 and a < code[k][0] + code[k][1] else None
edges = {(a, b) for a, b, _ in m['calls']}
n, miss = 0, set()
for l in subprocess.run(['arm-none-eabi-objdump', '-d', '--no-show-raw-insn', os.path.join(build, 'grimoire.elf')], capture_output=True, text=True).stdout.splitlines():
    x = re.match(r'^\s*([0-9a-f]+):\s+(?:bl|b\.w|b\.n|b|blx)\s+([0-9a-f]+) <', l)
    if x:
        a, b = at(int(x[1], 16)), at(int(x[2], 16))
        if a is not None and b is not None and a != b:
            n += 1
            if (a, b) not in edges:
                miss.add((S[a]['n'], S[b]['n']))
check(n > 1000 and not miss, f'{n} direct calls in the disassembly, all in the call graph {sorted(miss)[:8] or ""}')
lost = [s['n'] for s in S if s.get('open')]
check(not lost, f'every call through a pointer has a rule in config.json {lost or ""}')
check(not any(k['loops'] for k in m['stacks']), 'no loops in the calls: the depths are whole')
# Only one thread gives orders on the I2C bus once it runs: no command left to the USB thread may
out = {}
for a, b, _ in m['calls']:
    out.setdefault(a, set()).add(b)
def reaches(i, names):
    seen, todo = set(), [i]
    while todo:
        k = todo.pop()
        if k not in seen:
            seen.add(k)
            todo += out.get(k, ())
    return any(S[k]['n'] in names for k in seen)
flags = dict(re.findall(r'\{"\w+"\s*,\s*(cmd_\w+)\s*,\s*([^}]*)\}', open(os.path.join(fw, 'main.c')).read()))
both = [s['n'] for s in S if s['fn'] and s['n'] in flags and ('CMD_WAIT_MUTEX' not in flags[s['n']] or 'CMD_RUN_IN_UI' in flags[s['n']]) and reaches(s['id'], ('i2c_transfer', 'i2c_receive'))]
check(len(flags) > 30 and not both, f'no USB command uses the I2C bus beside the sweep {both or ""}')
over = [f"{k['name']}: {k['worst'] + k['overhead'] + k['interrupt'] - k['size']} B" for k in m['stacks'] if k['worst'] + k['overhead'] + k['interrupt'] > k['size']]
check(not over, f'the deepest calls fit every stack {over or ""}')
print('FAILED' if fails else 'ALL PASSED')
sys.exit(fails > 0)
