# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Carlos Andrioli <1162055+jandrioli@users.noreply.github.com>
import re,sys
def runs(raw):
    raw=re.sub(r'\x1b\][^\x1b]*\x1b\\','',raw)
    st=dict(fg=None,bg=None,b=0,i=0,u=0,s=0); out=[]
    pos=0
    for m in re.finditer(r'\x1b\[([0-9;]*)m|([^\x1b])',raw,flags=re.S):
        if m.group(2) is not None:
            ch=m.group(2).replace('\xa0',' ')
            if ch=='\n': out.append(('\n',None)); continue
            if ch==' ' and st['bg'] is None and not st['u'] and not st['s']: key=None   # invisible style on blank
            else: key=tuple(sorted(st.items()))
            out.append((ch,key)); continue
        p=m.group(1).split(';') if m.group(1) else ['0']; k=0
        while k<len(p):
            c=int(p[k]) if p[k] else 0
            if c==0: st=dict(fg=None,bg=None,b=0,i=0,u=0,s=0)
            elif c==1: st['b']=1
            elif c==3: st['i']=1
            elif c==4: st['u']=1
            elif c==9: st['s']=1
            elif c==38 and p[k+1]=='5': st['fg']=p[k+2]; k+=2
            elif c==48 and p[k+1]=='5': st['bg']=p[k+2]; k+=2
            elif c==38 and p[k+1]=='2': st['fg']='rgb'+'.'.join(p[k+2:k+5]); k+=4
            k+=1
    return out
def lines(runs_):
    ls=[[]]
    for ch,k in runs_:
        if ch=='\n': ls.append([])
        else: ls[-1].append((ch,k))
    return [[(c,k) for c,k in l] for l in ls]
g=lines(runs(open(sys.argv[1],encoding='utf-8').read())); m=lines(runs(open(sys.argv[2],encoding='utf-8').read()))
# compare by text-aligned lines: for each glow line find identical-text mdrioli line
def txt(l): return ''.join(c for c,_ in l).rstrip()
mi={}
for l in m: mi.setdefault(txt(l),[]).append(l)
total=bad=0; shown=0
for l in g:
    t=txt(l)
    if not t or t not in mi: continue
    o=mi[t][0]
    for (c1,k1),(c2,k2) in zip(l[:len(t)],o[:len(t)]):
        if c1==' ': continue
        total+=1
        if k1!=k2:
            bad+=1
            if shown<6: shown+=1; print('DIFF',repr(t[:50]),repr(c1),dict(k1 or {}),dict(k2 or {}))
print('compared chars',total,'style mismatches',bad)
