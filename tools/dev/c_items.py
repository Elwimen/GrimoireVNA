#!/usr/bin/env python3
# GrimoireVNA dev tool (GPL v3 or later). c_items.py FILE: list a C file's top-level items (start, end, kind, name, #if context)
# Used to split main.c for T025; see docs/research/handoff-2026-12-19-ui.md.
import re, sys, json
def items(path):
    L=open(path).read().split('\n')
    out=[]; depth=0; stack=[]; cur_start=None; pending=[]   # pending: comment/blank lines before an item
    i=0; n=len(L)
    def strip(l):  # drop strings/chars/comments roughly for brace counting
        l=re.sub(r'"(\\.|[^"\\])*"','""',l); l=re.sub(r"'(\\.|[^'\\])*'","''",l)
        l=re.sub(r'/\*.*?\*/','',l); l=l.split('//')[0]; return l
    in_block_comment=False; start=None
    while i<n:
        l=L[i]; s=l.strip()
        if depth==0 and start is None:
            if in_block_comment:
                if '*/' in l: in_block_comment=False
                i+=1; continue
            if s.startswith('/*') and '*/' not in s: in_block_comment=True; i+=1; continue
            if s.startswith('#'):
                m=re.match(r'#\s*(\w+)',s); d=m.group(1) if m else ''
                # macro continuation
                j=i
                while L[j].rstrip().endswith('\\'): j+=1
                if d in ('if','ifdef','ifndef'): stack.append([s]); out.append((i+1,j+1,'pp-open','',list(map(list,stack))))
                elif d in ('elif','else'): stack[-1].append(s); out.append((i+1,j+1,'pp-mid','',list(map(list,stack))))
                elif d=='endif': out.append((i+1,j+1,'pp-close','',list(map(list,stack)))); stack.pop()
                else: out.append((i+1,j+1,'pp-'+d, re.sub(r'#\s*\w+\s*','',s).split('(')[0].split()[0] if d=='define' else s, list(map(list,stack))))
                i=j+1; continue
            if s=='' or s.startswith('//') or (s.startswith('/*') and s.endswith('*/')): i+=1; continue
            start=i
        t=strip(l)
        if in_block_comment:
            if '*/' in l: in_block_comment=False
        depth+=t.count('{')-t.count('}')
        if depth==0 and (t.rstrip().endswith(';') or t.rstrip().endswith('}') ):
            txt=' '.join(L[start:i+1])
            m=re.search(r'VNA_SHELL_FUNCTION\((\w+)\)',txt) or re.search(r'(\w+)\s*\([^()]*\)\s*\{',txt) or re.search(r'(\w+)\s*(\[[^\]]*\])*\s*(=|;)',txt)
            name=m.group(1) if m else '?'
            kind='cmd' if 'VNA_SHELL_FUNCTION(' in txt else 'def'
            out.append((start+1,i+1,kind,name,list(map(list,stack)))); start=None
        i+=1
    return out
if __name__=='__main__':
    for it in items(sys.argv[1]):
        a,b,k,nm,st=it
        print(f"{a:5}-{b:5} {k:9} {nm:32} {' / '.join(x[-1] for x in st)}")
