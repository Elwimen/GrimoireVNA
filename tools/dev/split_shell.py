#!/usr/bin/env python3
# GrimoireVNA dev tool (GPL v3 or later): split firmware/main.c into main, commands, shell and header
# parts by top-level item (T025 draft, parked). Run from firmware/: OUT=/tmp python3 ../tools/dev/split_shell.py
import os, sys, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from c_items import items
SRC='main.c'                      # run from firmware/; writes split_*.c to OUT
OUT=os.environ.get('OUT', '/tmp')
L=open(SRC).read().split('\n'); N=len(L)
IT=items(SRC)
dest=['?']*(N+2)   # 1-based
CMD_DEFS={'capture_rle8','props_mode','rms','cmd_sd_card_mount','NANOVNA_VERSION','commands',
          'dt_stack_unused'}
SHELL_DEFS={'shell_stream','shell_thread','shell_line','shell_args','shell_nargs','shell_function',
            'dt_console_waiting','shell_printf','shell_write','shell_read','serial_shell_printf',
            'shell_update_speed','usb_IsActive','shell_reset_console','shell_check_connect',
            'shell_init_connection','VNAShell_parceLine','backspace','VNAShell_readLine',
            'VNAShell_executeLine','VNAShell_executeCMDLine','sd_card_load_config'}
HDR_DEFINES={'VNA_SHELL_NEWLINE_STR','VNA_SHELL_PROMPT_STR','VNA_SHELL_MAX_ARGUMENTS','VNA_SHELL_MAX_LENGTH',
             'VNA_FREQ_FMT_STR','VNA_SHELL_FUNCTION','CMD_WAIT_MUTEX','CMD_BREAK_SWEEP','CMD_RUN_IN_UI',
             'CMD_RUN_IN_LOAD','CMD_USE_BUS'}
CMD_DEFINES={'MAX_BANDWIDTH','MIN_BANDWIDTH'} | {d for d in ['SCAN_MASK_OUT_FREQ','SCAN_MASK_OUT_DATA0','SCAN_MASK_OUT_DATA1','SCAN_MASK_NO_CALIBRATION','SCAN_MASK_NO_EDELAY','SCAN_MASK_NO_S21OFFS','SCAN_MASK_BINARY']}
for a,b,k,nm,st in IT:
    if k in ('pp-open','pp-mid','pp-close'): d='ALL'
    elif k=='cmd': d='cmds'
    elif k=='pp-define':
        if nm in HDR_DEFINES: d='hdr'
        elif nm in CMD_DEFINES or nm.startswith('ENABLE_') or nm=='ENABLE_SD_CARD_COMMAND': d='cmds'
        elif nm=='PREPARE_STREAM': d='shell'
        elif nm=='VERSION' and a>1800: d='cmds'
        else: d='main'
    elif k.startswith('pp-'): d='main'
    elif nm in CMD_DEFS: d='cmds'
    elif nm in SHELL_DEFS: d='shell'
    elif nm=='sc_name': d='hdr'                       # the VNAShellCommand typedef
    elif nm=='THD_FUNCTION' and a>2600: d='shell'     # myshellThread
    elif nm=='?' and a in (2628,): d='shell'          # waThread2
    else: d='main'
    for i in range(a,b+1): dest[i]=d
# the #pragma pack lines around the typedef go to the header
for i in range(1,N+1):
    if dest[i]=='main' and L[i-1].startswith('#pragma pack') and 2195<i<2210: dest[i]='hdr'
# comments/blank lines: take the next assigned line's destination (pp-ALL counts as main)
nxt='main'
for i in range(N,0,-1):
    if dest[i]=='?': dest[i]=nxt
    else: nxt = dest[i] if dest[i]!='ALL' else 'main'
def emit(target):
    out=[L[i-1] for i in range(1,N+1) if dest[i] in (target,'ALL')]
    return prune(out)
def prune(lines):
    def is_code(l):
        s=l.strip(); return s!='' and not s.startswith('//') and not s.startswith('/*') and not s.startswith('*')
    changed=True
    while changed:
        changed=False
        # find innermost #if ... #endif blocks with no code (comments only) -> drop
        stack=[]
        for idx,l in enumerate(lines):
            s=l.strip()
            if re.match(r'#\s*if',s): stack.append([idx,False])
            elif re.match(r'#\s*(elif|else)',s): pass
            elif re.match(r'#\s*endif',s):
                st,has=stack.pop()
                if not has:
                    lines=lines[:st]+lines[idx+1:]; changed=True; break
                if stack: stack[-1][1]=True
            elif is_code(l) and stack: stack[-1][1]=True
        if changed: continue
        # empty #else/#elif branch right before #endif -> drop that directive
        for idx,l in enumerate(lines):
            if re.match(r'#\s*(else|elif)',l.strip()):
                j=idx+1
                while j<len(lines) and not is_code(lines[j]) and not lines[j].strip().startswith('#'): j+=1
                if j<len(lines) and re.match(r'#\s*endif',lines[j].strip()):
                    lines=lines[:idx]+lines[idx+1:]; changed=True; break
    # squeeze 3+ blank lines
    out=[]; blank=0
    for l in lines:
        blank = blank+1 if l.strip()=='' else 0
        if blank<3: out.append(l)
    return out
for t in ('main','cmds','shell','hdr'):
    open(os.path.join(OUT, 'split_'+t+'.c'), 'w').write('\n'.join(emit(t)))
from collections import Counter
print(Counter(dest[1:N+1]))
