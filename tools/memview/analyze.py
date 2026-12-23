# GrimoireVNA: what is where in the firmware's memory, from its own build. GPL v3 or later.
"""Reads one build (map file, ELF, object files, .su files) into one model for the memory viewer.

  map file        every placed piece: address, size, the object it came from
  ELF             symbols inside the pieces, their bytes, types and source lines (DWARF)
  object files    relocations: which function calls, points at or uses what. Exact, as the linker saw it
  .su files       each function's own stack frame, as gcc counted it (-fstack-usage)
  disassembly     frames of library and assembly functions (no .su), and calls through a pointer

The build is only read, never changed.
"""
import bisect
import json
import os
import re
import struct
import subprocess
from collections import defaultdict

from elftools.elf.elffile import ELFFile
from elftools.elf.relocation import RelocationSection

HERE = os.path.dirname(os.path.abspath(__file__))
R_ABS32, R_THM_CALL, R_THM_JUMP24, R_THM_JUMP19, R_THM_JUMP11, R_THM_JUMP8, R_PREL31 = 2, 10, 30, 51, 102, 103, 42
CALLS = {R_THM_CALL, R_THM_JUMP24, R_THM_JUMP19, R_THM_JUMP11, R_THM_JUMP8, 28, 29}
R_MOVW, R_MOVT = 47, 48
ALLOCATORS = re.compile(r'^(chHeap(Alloc|Free|Init|ObjectInit)|chCoreAlloc\w*|chPool(Alloc|Free|LoadArray)\w*|chThdCreateFrom\w+|_?_?(malloc|calloc|realloc|free)(_r)?|_sbrk(_r)?|ff_mem(alloc|free))$')


# ---------------------------------------------------------------------------------------------
# The map file
# ---------------------------------------------------------------------------------------------
def parse_map(path):
    """The pieces the linker placed, in address order within each output section."""
    lines = open(path, errors='replace').read().splitlines()
    try:
        i = next(k for k, l in enumerate(lines) if l.startswith('Linker script and memory map'))
    except StopIteration:
        raise ValueError('the map file is not complete yet')
    pieces, out = [], None
    pending = None
    for l in lines[i + 1:]:
        if l.startswith('Cross Reference Table') or l.startswith('OUTPUT('):
            break
        m = re.match(r'^(\S+)(?:\s+0x([0-9a-f]+)\s+0x([0-9a-f]+).*)?$', l)
        if m and not l.startswith(' ') and not re.match(r'^(LOAD|START|END|ASSERT|\d|/DISCARD)', l):
            out = m.group(1)
            pending = None
            continue
        m = re.match(r'^ (\*fill\*)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)', l)
        if m:
            pieces.append(dict(out=out, sec='*fill*', addr=int(m[2], 16), size=int(m[3], 16), obj=''))
            continue
        m = re.match(r'^ ([^\s*(]\S*)(?:\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*))?$', l)
        if m:
            if m[2]:
                pieces.append(dict(out=out, sec=m[1], addr=int(m[2], 16), size=int(m[3], 16), obj=m[4].strip()))
                pending = None
            else:
                pending = m[1]
            continue
        m = re.match(r'^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$', l)
        if m and pending:
            pieces.append(dict(out=out, sec=pending, addr=int(m[1], 16), size=int(m[2], 16), obj=m[3].strip()))
        pending = None
    return pieces


def short_obj(obj):
    m = re.search(r'([^/]+)\.a\(([^)]+)\)$', obj)
    return f'{m[1]}: {m[2]}' if m else os.path.basename(obj)


# ---------------------------------------------------------------------------------------------
# DWARF: where a symbol is written, and its type
# ---------------------------------------------------------------------------------------------
class Dwarf:
    def __init__(self, elf, fw):
        self.at, self.sizes = defaultdict(list), {}   # address -> what is declared there (the modules' data share addresses)
        self.fw = fw
        self.memo = {}
        if not elf.has_dwarf_info():
            return
        dw = elf.get_dwarf_info()
        for cu in dw.iter_CUs():
            try:
                lp = dw.line_program_for_CU(cu)
                files = self.files(lp, cu)
            except Exception:
                files = {}
            self.walk(cu.get_top_DIE(), files, None)

    def files(self, lp, cu):
        h, v5 = lp.header, lp.header.version >= 5
        dirs = [d.decode(errors='replace') if isinstance(d, bytes) else str(d) for d in h.include_directory]
        comp = cu.get_top_DIE().attributes.get('DW_AT_comp_dir')
        comp = comp.value.decode(errors='replace') if comp else self.fw
        res = {}
        for k, f in enumerate(h.file_entry):
            d = dirs[f.dir_index if v5 else f.dir_index - 1] if (v5 or f.dir_index) and dirs else comp
            res[k if v5 else k + 1] = os.path.normpath(os.path.join(comp, d, f.name.decode(errors='replace')))
        return res

    def walk(self, die, files, _):
        # Top level and inside functions (static locals); types are read when a variable needs them
        for c in die.iter_children():
            if c.tag == 'DW_TAG_variable':
                a = c.attributes
                loc = a.get('DW_AT_location')
                if loc is not None and isinstance(loc.value, (list, bytes)) and len(loc.value) == 5 and loc.value[0] == 0x03:
                    addr = struct.unpack('<I', bytes(loc.value[1:5]))[0]
                    d = c
                    while 'DW_AT_type' not in d.attributes and ('DW_AT_specification' in d.attributes or 'DW_AT_abstract_origin' in d.attributes):
                        d = d.get_DIE_from_attribute('DW_AT_specification' if 'DW_AT_specification' in d.attributes else 'DW_AT_abstract_origin')
                    e = self.note(addr, c, d, files)
                    if 'DW_AT_type' in d.attributes:
                        t = self.to(d)
                        e['t'], e['m'] = self.name(t), self.layout(t)
            elif c.tag == 'DW_TAG_subprogram':
                a = c.attributes
                if 'DW_AT_low_pc' in a:
                    d = c.get_DIE_from_attribute('DW_AT_abstract_origin') if 'DW_AT_abstract_origin' in a else c
                    self.note(a['DW_AT_low_pc'].value & ~1, c, d, files)
                self.walk(c, files, c)
            elif c.tag == 'DW_TAG_lexical_block':
                self.walk(c, files, c)
            elif c.tag in ('DW_TAG_typedef', 'DW_TAG_structure_type') and 'DW_AT_name' in c.attributes:
                n = c.attributes['DW_AT_name'].value.decode(errors='replace')
                if n in ('thread_t', 'ch_thread') and n not in self.sizes:
                    self.sizes[n] = self.size(c)

    def note(self, addr, c, d, files):
        e = dict(n='', src=None, t=None, m=None, cu=os.path.basename(files.get(0) or files.get(1) or ''))
        for x in (d, c):
            a = x.attributes
            if 'DW_AT_name' in a:
                e['n'] = a['DW_AT_name'].value.decode(errors='replace')
            if 'DW_AT_decl_file' in a and 'DW_AT_decl_line' in a and files.get(a['DW_AT_decl_file'].value):
                e['src'] = (files[a['DW_AT_decl_file'].value], a['DW_AT_decl_line'].value)
        self.at[addr].append(e)
        return e

    def find(self, s):
        """What symbol s is: the declaration at its address with its name, and for a module's data its file."""
        v = [e for e in self.at.get(s['a'], []) if e['n'] == s['n'].split('.')[0]]
        stem = os.path.basename(s['o']).rsplit('.o', 1)[0]
        same = [e for e in v if e['src'] and os.path.splitext(os.path.basename(e['src'][0]))[0] == stem]
        if s['out'].startswith('.gvb_'):
            v = same
        return (same or v or [None])[0]

    def to(self, die):
        return die.get_DIE_from_attribute('DW_AT_type') if 'DW_AT_type' in die.attributes else None

    def strip(self, die):
        while die is not None and die.tag in ('DW_TAG_typedef', 'DW_TAG_const_type', 'DW_TAG_volatile_type'):
            die = self.to(die)
        return die

    def size(self, die):
        die = self.strip(die)
        if die is None:
            return 0
        if 'DW_AT_byte_size' in die.attributes:
            return die.attributes['DW_AT_byte_size'].value
        if die.tag == 'DW_TAG_array_type':
            n = 1
            for d in self.dims(die):
                n *= d
            return n * self.size(self.to(die))
        return 4 if die.tag == 'DW_TAG_pointer_type' else 0

    def dims(self, die):
        r = []
        for c in die.iter_children():
            if c.tag == 'DW_TAG_subrange_type':
                a = c.attributes
                v = a['DW_AT_count'].value if 'DW_AT_count' in a else a['DW_AT_upper_bound'].value + 1 if 'DW_AT_upper_bound' in a else 0
                r.append(v if isinstance(v, int) else 0)
        return r

    def name(self, die, depth=0):
        if die is None:
            return 'void'
        if die.offset in self.memo:
            return self.memo[die.offset]
        n = die.attributes['DW_AT_name'].value.decode(errors='replace') if 'DW_AT_name' in die.attributes else None
        t = die.tag
        if depth > 6:
            r = n or '…'
        elif t == 'DW_TAG_pointer_type':
            i = self.to(die)
            r = 'function pointer' if i is not None and i.tag == 'DW_TAG_subroutine_type' else self.name(i, depth + 1) + ' *'
        elif t in ('DW_TAG_const_type', 'DW_TAG_volatile_type'):
            i = self.to(die)
            q = 'const' if t == 'DW_TAG_const_type' else 'volatile'
            s = self.name(i, depth + 1)
            r = f'{s} {q}' if i is not None and i.tag == 'DW_TAG_pointer_type' else f'{q} {s}'
        elif t == 'DW_TAG_array_type':
            s, i = '', self.to(die)
            s = ''.join(f'[{d}]' for d in self.dims(die))
            r = self.name(i, depth + 1) + s
        elif n:
            r = {'DW_TAG_structure_type': 'struct ', 'DW_TAG_union_type': 'union ', 'DW_TAG_enumeration_type': 'enum '}.get(t, '') + n
        else:
            r = {'DW_TAG_structure_type': 'struct', 'DW_TAG_union_type': 'union', 'DW_TAG_enumeration_type': 'enum'}.get(t, '?')
        self.memo[die.offset] = r
        return r

    def layout(self, die):
        """A struct's members (of an array: of one element): offset, size, type, name."""
        die = self.strip(die)
        stride = 0
        if die is not None and die.tag == 'DW_TAG_array_type':
            die = self.strip(self.to(die))
            stride = self.size(die)
        if die is None or die.tag not in ('DW_TAG_structure_type', 'DW_TAG_union_type'):
            return None
        r = []
        for c in die.iter_children():
            if c.tag == 'DW_TAG_member':
                a = c.attributes
                off = a['DW_AT_data_member_location'].value if 'DW_AT_data_member_location' in a else 0
                t = self.to(c)
                r.append([off if isinstance(off, int) else 0, self.size(t), self.name(t), a['DW_AT_name'].value.decode(errors='replace') if 'DW_AT_name' in a else '(anonymous)'])
        return dict(stride=stride, m=r)


# ---------------------------------------------------------------------------------------------
# The disassembly: frames without a .su, and calls through a pointer
# ---------------------------------------------------------------------------------------------
def disassemble(elf_path, objdump):
    txt = subprocess.run([objdump, '-d', '--no-show-raw-insn', elf_path], capture_output=True, text=True, check=True).stdout
    frames, blx = defaultdict(int), defaultdict(list)
    cur, held = None, {}                             # held: register -> offset in the table it was last loaded from
    for l in txt.splitlines():
        m = re.match(r'^([0-9a-f]{8}) <(.+)>:$', l)
        if m:
            cur, held = int(m[1], 16), {}
            continue
        m = re.match(r'^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$', l)
        if not m or cur is None:
            continue
        op, arg = m[2], re.split(r'\s*[@;]', m[3])[0].strip()
        if op.startswith(('push', 'stmdb')) and (op.startswith('push') or arg.startswith('sp!')):
            regs = re.search(r'\{([^}]*)\}', arg)
            if regs:
                n = 0
                for r in regs[1].split(','):
                    r = r.strip()
                    a = re.match(r'r(\d+)-r(\d+)', r)
                    n += int(a[2]) - int(a[1]) + 1 if a else 1
                frames[cur] += 4 * n
        elif op.startswith('vpush'):
            for a, b in re.findall(r's(\d+)(?:-s(\d+))?', arg):
                frames[cur] += 4 * (int(b or a) - int(a) + 1)
            for a, b in re.findall(r'd(\d+)(?:-d(\d+))?', arg):
                frames[cur] += 8 * (int(b or a) - int(a) + 1)
        elif op.startswith('sub') and re.match(r'sp(, sp)?, #(\d+)', arg):
            frames[cur] += int(re.search(r'#(\d+)', arg)[1])
        elif op.startswith('str') and re.search(r'\[sp, #-(\d+)\]!', arg):
            frames[cur] += int(re.search(r'#-(\d+)', arg)[1])
        elif op == 'blx' and re.match(r'r\d+|ip|lr', arg) or op == 'bx' and re.match(r'(r\d+|ip)\b', arg):
            blx[cur].append((int(m[1], 16), held.get(re.match(r'\w+', arg)[0])))
        m = re.match(r'(r\d+|ip|lr), \[(\w+)(?:, #(-?\d+))?\]$', arg)
        if op.startswith('ldr') and re.match(r'(\w+), ', arg):
            reg = re.match(r'\w+', arg)[0]
            held[reg] = int(m[3] or 0) if m and m[2] not in ('pc', 'sp') and op in ('ldr', 'ldr.w') else None
            if op.startswith('ldrd'):
                held[re.match(r'\w+, (\w+)', arg)[1]] = None
        elif op in ('mov', 'mov.w') and re.match(r'(\w+), (r\d+|ip|lr)$', arg):
            a, b = arg.split(', ')
            held[a] = held.get(b)
        elif re.match(r'(add|sub|mov|and|orr|lsl|lsr|mvn|bic|eor|mul)', op) and re.match(r'(r\d+|ip|lr)\b', arg):
            held[re.match(r'\w+', arg)[0]] = None
    return frames, blx


# ---------------------------------------------------------------------------------------------
# The model
# ---------------------------------------------------------------------------------------------
KIND_OF_OUT = [('.partb', 'const'), ('vectors', 'const'), ('.rodata', 'const'), ('.ARM', 'const'), ('.data', 'data'), ('.bss', 'bss'),
               ('.ram4', 'bss'), ('.gvb_', 'bss'), ('.text', 'code'), ('.gv_partc_end', 'const'), ('.gv_partc', 'code')]


def kind_of(out, sec):
    if sec == '*fill*':
        return 'pad'
    if re.match(r'^\.(rodata|partb_|gv_partc_)', sec) or sec.startswith('.rodata'):
        return 'const'
    if sec.startswith('.text'):
        return 'code'
    for p, k in KIND_OF_OUT:
        if (out or '').startswith(p):
            return k
    return 'const'


def analyze(build, fw, prefix='arm-none-eabi-'):
    cfg = json.load(open(os.path.join(HERE, 'config.json')))
    root = os.path.dirname(fw)
    elf_path, map_path = os.path.join(build, 'grimoire.elf'), os.path.join(build, 'grimoire.map')
    elf = ELFFile(open(elf_path, 'rb'))
    pieces = parse_map(map_path)
    symtab = elf.get_section_by_name('.symtab')
    alloc = [(i, s) for i, s in enumerate(elf.iter_sections()) if s['sh_flags'] & 2 and s['sh_size']]
    secname = {i: s.name for i, s in alloc}
    absolute, glob, by_sec, src_file = {}, {}, defaultdict(list), None
    for s in symtab.iter_symbols():
        t, b, n = s['st_info']['type'], s['st_info']['bind'], s.name
        if t == 'STT_FILE':
            src_file = n
            continue
        if s['st_shndx'] == 'SHN_ABS':
            absolute[n] = s['st_value']
        if not isinstance(s['st_shndx'], int) or n.startswith(('$', '.L')) or not n:
            continue
        v = s['st_value'] & ~1 if t == 'STT_FUNC' else s['st_value']
        if b != 'STB_LOCAL':
            glob[n] = v
        if s['st_shndx'] in secname and t != 'STT_SECTION':
            by_sec[secname[s['st_shndx']]].append((v, s['st_size'], n, t, b))
    fw_rel = lambda p: os.path.relpath(p, root) if p and os.path.isabs(p) else p
    dw = Dwarf(elf, fw)

    # Pieces to symbols. An overlay's modules share addresses, so a symbol's key is its output section and address
    # (the stacks and what is left for a heap have no object: the stacks are added below)
    pieces = [p for p in pieces if p['size'] and p['out'] in secname.values() and p['out'] not in ('.mstack', '.pstack', '.heap')]
    syms, index = [], {}
    for v in by_sec.values():
        v.sort()
    placed = defaultdict(list)                       # (object, section name) -> places, in order
    for p in pieces:
        placed[(p['obj'], p['sec'])].append(p)
        inside = by_sec[p['out']]
        lo = bisect.bisect_left(inside, (p['addr'],))
        here = {}
        for v, size, n, t, b in inside[lo:]:
            if v >= p['addr'] + p['size']:
                break
            if t in ('STT_FUNC', 'STT_OBJECT') or (t == 'STT_NOTYPE' and p['obj'].endswith(('v7m.o', ')'))):
                old = here.get(v)
                if not old or (size, b != 'STB_LOCAL') > (old[1], old[4] != 'STB_LOCAL'):
                    here[v] = (v, size, n, t, b)
        kind = kind_of(p['out'], p['sec'])
        if re.search(r'\.(str|cst)\d+(\.\d+)?$', p['sec']):   # the linker keeps every file's strings (or equal constants) once, in the first file's piece
            here = {p['addr']: (p['addr'], p['size'], 'text strings of all files' if '.str' in p['sec'] else 'shared constants', '', 'STB_LOCAL')}
        rows, at, end = sorted(here.values()), p['addr'], p['addr'] + p['size']
        base = re.sub(r'^\.(text|rodata|data|bss|ram4|ram4_init)\.?', '', p['sec'])
        if not rows:
            rows = [(p['addr'], p['size'], '(padding)' if kind == 'pad' else base or f"({p['sec']})", '', 'STB_LOCAL')]
        for k, (v, size, n, t, b) in enumerate(rows):
            nxt = rows[k + 1][0] if k + 1 < len(rows) else end
            if k == 0 and v > at:                    # bytes before the first symbol
                v, nxt = at, nxt
            s = dict(id=len(syms), n=n, a=v, z=nxt - v, k=kind, o=p['obj'], out=p['out'], sec=p['sec'], g=int(b != 'STB_LOCAL'), fn=int(t == 'STT_FUNC' or kind == 'code'))
            if kind in ('const', 'pad'):
                s['fn'] = 0
            if s['n'] in ('text strings of all files', 'shared constants'):
                s['merged'] = 1
            syms.append(s)
            index[(p['out'], v)] = s['id']
    starts = defaultdict(list)
    for s in syms:
        starts[s['out']].append((s['a'], s['id']))
    for v in starts.values():
        v.sort()
    overlay = {o for o in starts if o.startswith('.gvb_')}
    normal = sorted(x for o, v in starts.items() if o not in overlay for x in v)

    def find(addr, out=None):
        v = starts[out] if out in overlay else normal
        k = bisect.bisect_right(v, (addr, 1 << 30)) - 1
        if k >= 0 and addr < v[k][0] + max(1, syms[v[k][1]]['z']):
            return v[k][1]
        return None

    # The stacks are sections of the linker script with no object in the map
    for i, s in alloc:
        if s.name in ('.mstack', '.pstack'):
            n = {'.mstack': 'interrupt stack', '.pstack': 'main() stack'}[s.name]
            syms.append(dict(id=len(syms), n=n, a=s['sh_addr'], z=s['sh_size'], k='stack', o='', out=s.name, sec=s.name, g=0, fn=0))
    for s in syms:
        if s['k'] == 'bss' and re.search(cfg['stack_symbols'], s['n']):
            s['k'] = 'stack'

    # Relocations: who uses what
    calls, uses, points = defaultdict(lambda: defaultdict(int)), defaultdict(lambda: defaultdict(int)), defaultdict(lambda: defaultdict(int))
    for obj in sorted({p['obj'] for p in pieces if p['obj'].endswith('.o')}):
        path = os.path.join(fw, obj)
        if not os.path.exists(path):
            continue
        with open(path, 'rb') as f:
            o = ELFFile(f)
            seen, where = defaultdict(int), {}       # section index -> its place
            for i, s in enumerate(o.iter_sections()):
                if s['sh_flags'] & 2 and s['sh_size']:
                    v = placed.get((obj, s.name), [])
                    k = seen[s.name]
                    # the same name twice in one object: those kept keep their order; sizes tell them apart
                    while k < len(v) and v[k]['size'] != s['sh_size'] and len(v) > 1:
                        k += 1
                    if k < len(v):
                        where[i] = v[k]
                        seen[s.name] = k + 1
            st = o.get_section_by_name('.symtab')
            for r in o.iter_sections():
                if not isinstance(r, RelocationSection) or r['sh_info'] not in where:
                    continue
                home, data = where[r['sh_info']], None
                target_sec = o.get_section(r['sh_info'])
                for rel in r.iter_relocations():
                    t = rel['r_info_type']
                    if t in (R_PREL31, 0) or t == R_MOVT:
                        continue
                    src = find(home['addr'] + rel['r_offset'], home['out'])
                    y = st.get_symbol(rel['r_info_sym'])
                    add = 0
                    if t == R_ABS32 and target_sec['sh_type'] != 'SHT_NOBITS':
                        data = data if data is not None else target_sec.data()
                        add = struct.unpack_from('<i', data, rel['r_offset'])[0]
                    if isinstance(y['st_shndx'], int):
                        w = where.get(y['st_shndx'])
                        if not w:
                            continue
                        v = y['st_value'] & ~1 if y['st_info']['type'] == 'STT_FUNC' else y['st_value']
                        off = v + (add & ~1 if y['st_info']['type'] == 'STT_FUNC' else add)
                        if not 0 <= off <= w['size']:
                            off = min(max(v, 0), w['size'] - 1)
                        dst = find(w['addr'] + min(off, w['size'] - 1), w['out'])
                    elif y.name in glob:
                        dst = find(glob[y.name])
                    else:
                        continue
                    if src is None or dst is None or src == dst:
                        continue
                    if t in CALLS:
                        calls[src][dst] += 1
                    elif syms[dst]['fn']:
                        points[src][dst] += 1
                    else:
                        uses[src][dst] += 1

    # Library members have no object file here: their calls from the disassembly's direct branches
    frames, blx = disassemble(elf_path, prefix + 'objdump')
    lib = {s['a']: s['id'] for s in syms if s['fn'] and s['o'].endswith(')')}
    if lib:
        txt = subprocess.run([prefix + 'objdump', '-d', '--no-show-raw-insn', elf_path], capture_output=True, text=True).stdout
        cur = None
        for l in txt.splitlines():
            m = re.match(r'^([0-9a-f]{8}) <', l)
            if m:
                cur = find(int(m[1], 16))
                continue
            if cur is None or not syms[cur]['o'].endswith(')'):
                continue
            m = re.match(r'^\s*[0-9a-f]+:\s+(b\S*)\s+([0-9a-f]+) <', l)
            if m:
                d = find(int(m[2], 16))
                if d is not None and d != cur and syms[d]['fn']:
                    calls[cur][d] += 1

    # Stack frames: gcc's own numbers, else counted from the instructions that move sp
    su = defaultdict(list)
    for f in os.listdir(os.path.join(build, 'obj')):
        if f.endswith('.su'):
            for l in open(os.path.join(build, 'obj', f)):
                w = l.rstrip('\n').split('\t')
                m = re.match(r'(.*):(\d+):\d+:(.+)$', w[0])
                if m:
                    su[(f[:-3], m[3])].append((int(w[1]), w[2], m[1], int(m[2])))
    loads = {}                                       # function -> offsets its pointer calls load from; None: not known
    for s in syms:
        if not s['fn']:
            continue
        stem, d = os.path.basename(s['o']).rsplit('.o', 1)[0], dw.find(s)
        v = su.get((stem, s['n'])) or su.get((stem, s['n'].rsplit('.', 1)[0])) or su.get((stem, s['n'].split('.')[0]))
        if v:
            pick = v[0]
            if len(v) > 1 and d and d['src']:
                pick = min(v, key=lambda x: abs(x[3] - d['src'][1]))
            s['f'], s['fq'] = pick[0], 'gcc' if pick[1] == 'static' else pick[1]
            s['src'] = [fw_rel(os.path.normpath(os.path.join(fw, pick[2]))), pick[3]]
        else:
            s['f'], s['fq'] = frames.get(s['a'], 0), 'counted'
        if s['n'] in cfg['frames']:
            s['f'], s['fq'] = cfg['frames'][s['n']]
        at = [o for a in list(blx) if s['a'] <= a < s['a'] + s['z'] for _, o in blx[a]]
        s['ind'], loads[s['id']] = len(at), None if None in at else set(at)
    for s in syms:
        d = dw.find(s)
        if d and d['src'] and 'src' not in s:
            s['src'] = [fw_rel(d['src'][0]), d['src'][1]]
        if d and d['t'] and not s['fn'] and s['k'] != 'pad':
            s['t'] = d['t']
            if d['m']:
                s['m'] = d['m']
        path = s.get('src', [''])[0]
        s['file'] = source_of(s, path, fw, root)

    # Calls through a pointer: the functions a table of that type points at (config.json)
    def pointers(rule, only=None):
        got = set()
        for s in syms if 'type' in rule else []:
            t = re.sub(r'\b(const|volatile|struct) ', '', s.get('t', '')).split('[')[0]
            if t != rule['type'] or 'm' not in s:
                continue
            m = s['m']
            want = [x for x in m['m'] if (x[3] in rule['member'] if 'member' in rule else x[1] == 4 and (only is None or x[0] in only))]
            raw = image_bytes(elf, s['a'], s['z']) if s['k'] == 'const' or s['k'] == 'data' else None
            for k in range((s['z'] // m['stride'] if m['stride'] else 1) if raw else 0):
                at = k * m['stride']
                if 'where' in rule:                  # only the rows whose member has none / some of these bits
                    f = next(x for x in m['m'] if x[3] == rule['where']['member'])
                    v = int.from_bytes(raw[at + f[0]:at + f[0] + f[1]], 'little')
                    if bool(v & rule['where']['bits']) != rule['where']['set']:
                        continue
                for off, *_ in want:
                    p = struct.unpack_from('<I', raw, at + off)[0]
                    d = find(p & ~1) if p & 1 else None
                    if d is not None and syms[d]['fn']:
                        got.add(d)
        if 'names' in rule:
            got |= {s['id'] for s in syms if s['fn'] and re.fullmatch(rule['names'], s['n']) and re.search(rule.get('in', ''), s['file'])}
        if 'given_by' in rule:                       # the functions that caller hands over as an argument
            for s in syms:
                if re.fullmatch(rule['given_by'], s['n']):
                    got |= set(points[s['id']])
        return got
    via = defaultdict(set)
    match = lambda s, pat, f: s['fn'] and re.fullmatch(pat, s['n'].split('.')[0]) and re.search(f, s['file'])
    known = {}
    ruled = set()                                    # a rule speaks for it, even when its table is empty
    special = []                                     # rules for one caller only
    for k, rule in enumerate(cfg['indirect']):
        for s in syms:
            if match(s, rule['from'], rule.get('file', '')) and s['ind']:
                only = loads[s['id']]
                ruled.add(s['id'])
                key = (k, None if only is None else frozenset(only))
                if key not in known:
                    known[key] = pointers(rule, only)
                if 'when' in rule:
                    special.append((s['id'], rule['when'], known[key] - {s['id']}))
                else:
                    via[s['id']] |= known[key] - {s['id']}

    # Worst-case depth below each function. A function whose pointer call depends on who called it
    # gets a copy per such caller: base[copy] is the function
    out_edges = {s['id']: set(calls[s['id']]) | via[s['id']] for s in syms if s['fn']}
    base, top = {}, len(syms) + 1000
    copies = defaultdict(set)
    for i, when, targets in special:
        for s in syms:
            if s['fn'] and re.fullmatch(when, s['n'].split('.')[0]) and i in calls[s['id']]:
                copies[(s['id'], i)] |= targets
    for (caller, i), targets in copies.items():
        base[top] = i
        out_edges[top] = set(calls[i]) | targets
        out_edges[caller] = (out_edges[caller] - {i}) | {top}
        top += 1
    out_edges = {i: sorted(v) for i, v in out_edges.items()}
    own = lambda i: syms[base.get(i, i)]
    depth, best, loops = {}, {}, set()

    def walk(i, stack):
        if i in depth:
            return depth[i]
        stack.add(base.get(i, i))
        d, b = 0, None
        for j in out_edges.get(i, []):
            if base.get(j, j) in stack:
                loops.add((base.get(i, i), base.get(j, j)))
                continue
            x = walk(j, stack)
            if x > d:
                d, b = x, j
        stack.discard(base.get(i, i))
        depth[i] = d + own(i)['f']
        best[i] = b
        return depth[i]
    import sys
    sys.setrecursionlimit(10000)
    for i in list(out_edges):
        walk(i, set())
    for i, d in depth.items():
        if i in base:
            continue
        syms[i]['d'], syms[i]['next'] = d, best[i]
        syms[i]['open'] = int(syms[i]['ind'] > 0 and i not in ruled and syms[i]['n'] not in cfg['ignore_indirect'])
    copy_next = {i: [base[i], best[i], depth[i]] for i in base}

    def below(i):
        seen, todo = set(), [i]
        while todo:
            k = todo.pop()
            if k not in seen:
                seen.add(k)
                todo += out_edges.get(k, [])
        return seen
    stacks = []
    for c in cfg['stacks']:
        area = next((s for s in syms if s['n'] == c['area']), None)
        roots = [s['id'] for s in syms if s['fn'] and re.fullmatch(c['root'], s['n'])]
        if not area or not roots:
            continue
        roots.sort(key=lambda i: -depth[i])
        over = (dw.sizes.get('ch_thread') or dw.sizes.get('thread_t') or 0) if c.get('thread') else 0
        irq = c.get('interrupt', 0)
        reach = set().union(*(below(r) for r in roots))
        stacks.append(dict(name=c['name'], area=area['id'], size=area['z'], roots=roots, overhead=over, interrupt=irq,
                           worst=depth[roots[0]], open=sorted((i for i in reach if i < len(syms) and syms[i].get('open')), key=lambda i: -syms[i]['f']),
                           loops=[[a, b] for a, b in sorted(loops) if a in reach and b in reach], note=c.get('note', '')))

    # Regions, from the firmware's own memory map (platform/memmap.h exports it as __mm_*)
    regions = []
    for r in cfg['regions']:
        base = absolute.get(r['base']) if isinstance(r['base'], str) else r['base']
        end = absolute[r['end']] if 'end' in r and r['end'] in absolute else None
        size = r.get('bytes') or (end - base if end else absolute.get(r.get('size')))
        if base is None or not size:
            continue
        ids = [s['id'] for s in syms if base <= s['a'] < base + size]
        if r.get('overlay'):
            groups = defaultdict(list)
            for i in ids:
                groups[syms[i]['out'][5:]].append(i)
            views = [dict(name=k, ids=v, used=sum(syms[i]['z'] for i in v)) for k, v in groups.items()]
            used = max((v['used'] for v in views), default=0)
        else:
            views, used = None, sum(syms[i]['z'] for i in ids)
        extra = []
        if r['id'] == 'flash':                       # .data's start values sit after part A's code
            d = elf.get_section_by_name('.data')
            lma = absolute.get('_textdata_start') or glob.get('_textdata_start')
            if d and lma:
                extra.append(dict(n='start values of .data', a=lma, z=d['sh_size'], k='data'))
        if r['id'] == 'partb':                       # the modules' start values
            for n, v in sorted(absolute.items()):
                if n.startswith('__load_start_gvb_'):
                    stop = absolute.get(n.replace('start', 'stop'), v)
                    if stop > v:
                        extra.append(dict(n=f'start values of module {n[17:]}', a=v, z=stop - v, k='data'))
        for e in extra:
            s = dict(id=len(syms), n=e['n'], a=e['a'], z=e['z'], k=e['k'], o='', out='', sec='(load image)', g=0, fn=0, file='(linker)')
            syms.append(s)
            ids.append(s['id'])
            used += s['z']
        ids.sort(key=lambda i: syms[i]['a'])
        regions.append(dict(id=r['id'], name=r['name'], a=base, z=size, used=used, ids=ids, views=views, row=r['row'], note=r['note'], external=r.get('external', False)))

    # Heap
    heap = [s['id'] for s in syms if s['fn'] and ALLOCATORS.match(s['n'])]
    ram = next((r for r in regions if r['id'] == 'ram'), None)
    version = None
    m = re.search(rb'GrimoireVNA [\w.\-]+', open(elf_path, 'rb').read())
    if m:
        version = m[0].decode()
    for s in syms:
        s['o'] = short_obj(s['o'])
        s.setdefault('file', s['o'] or '(linker)')
    edges = lambda e: [[a, b, n] for a, v in e.items() for b, n in v.items()]
    return dict(version=version, built=os.path.getmtime(elf_path), map=os.path.relpath(map_path, root), root=root,
                syms=syms, copies=copy_next, regions=regions, stacks=stacks, heap=heap, heap_free=ram['z'] - ram['used'] if ram else 0,
                calls=edges(calls), uses=edges(uses), points=edges(points), via=[[a, b] for a, v in via.items() for b in v],
                absolute=sorted(([n, v] for n, v in absolute.items() if not re.match(r'__ram[1-35-7]', n)), key=lambda x: x[0]))


def source_of(s, path, fw, root):
    """The source file for grouping: from DWARF, else from the object's name."""
    if path and not path.startswith('..') and not s.get('merged'):
        return path
    if s['n'] in ('text strings of all files', 'shared constants'):
        return '(merged by the linker)'
    if s['k'] == 'pad':
        return '(padding)'
    if s['k'] == 'stack' and not s['o']:
        return '(stacks)'
    if s['o'].endswith(')'):
        return 'toolchain/' + short_obj(s['o']).split(':')[0]
    return s['o'] and os.path.basename(s['o']) or '(linker)'


def image_bytes(elf, addr, n):
    for s in elf.iter_sections():
        if s['sh_flags'] & 2 and s['sh_type'] != 'SHT_NOBITS' and s['sh_addr'] <= addr < s['sh_addr'] + s['sh_size']:
            o = addr - s['sh_addr']
            return s.data()[o:o + n]
    return None


if __name__ == '__main__':
    import sys
    import time
    fw = os.path.abspath(os.path.join(HERE, '..', '..', 'firmware'))
    t = time.time()
    m = analyze(next((a for a in sys.argv[1:] if a[0] != '-'), os.path.join(fw, 'build')), fw)
    S = m['syms']
    if '--open' in sys.argv:
        sys.argv.remove('--open')
        print('calls through a pointer with no rule:', ', '.join(f"{s['n']} ({s['file']})" for s in S if s.get('open')))
    print(f"{m['version']}: {len(S)} symbols, {len(m['calls'])} calls, {len(m['uses'])} uses, {time.time() - t:.1f} s")
    for r in m['regions']:
        print(f"  {r['name']:<22} {r['used']:>7} / {r['z']:>7}")
    for k in m['stacks']:
        print(f"  stack {k['name']}: {k['worst']} + {k['overhead']} + {k['interrupt']} of {k['size']}, {len(k['open'])} unresolved, {len(k['loops'])} loops")
        i, c = k['roots'][0], []
        while i is not None:
            b, n = (m['copies'][i][0], m['copies'][i][1]) if i in m['copies'] else (i, S[i]['next'])
            c.append(f"{S[b]['n']}:{S[b]['f']}")
            i = n
        print('    ' + ' > '.join(c))
        print('    open: ' + ', '.join(S[i]['n'] for i in k['open']))
