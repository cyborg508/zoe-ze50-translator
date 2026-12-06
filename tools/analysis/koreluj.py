import sys,math
from wczytaj import *
fr=czytaj(F14)
last={}; rows=[]; nxt=None
for t,ch,i,d in fr:
    last[(ch,i)]=d
    if nxt is None: nxt=t+3
    if t>=nxt:
        nxt+=0.1
        if all(k in last for k in [('can0','155'),('can0','424'),('can0','425'),('can1','36C'),('can1','381'),('can1','382'),('can1','3EF'),('can1','6BE')]):
            rows.append(dict(last))
def tg(r):
    d=r[('can0','155')]; e=r[('can0','424')]; f=r[('can0','425')]
    return {'soc155':(d[4]<<8)|d[5],'u155':((d[6]&3)<<8)|d[7],'regen424':e[2],'dis424':e[3],'425b0':f[0],'425b1':f[1],'425b01':(f[0]<<8)|f[1]}
def cands(r):
    out={}
    for (ch,i),d in r.items():
        if ch!='can1' or i.startswith('5') or i in('4AE','4AF'): continue
        n=len(d)
        for b in range(n):
            out[f"{i}.B{b}"]=d[b]
        for b in range(n-1):
            out[f"{i}.B{b}{b+1}"]=(d[b]<<8)|d[b+1]
        bits=int.from_bytes(d,'big'); L=8*n
        for st in range(0,L-11,4):
            for ln in (10,11,12,13,14,15):
                if st+ln<=L: out[f"{i}.bit{st}+{ln}"]=(bits>>(L-st-ln))&((1<<ln)-1)
    return out
T=[tg(r) for r in rows]; C=[cands(r) for r in rows]
def corr(a,b):
    n=len(a); ma=sum(a)/n; mb=sum(b)/n
    va=sum((x-ma)**2 for x in a); vb=sum((y-mb)**2 for y in b)
    if va==0 or vb==0: return 0
    return sum((x-ma)*(y-mb) for x,y in zip(a,b))/math.sqrt(va*vb)
for name in T[0]:
    a=[t[name] for t in T]
    print(f"== {name}: zakres {min(a)}..{max(a)} (hex {min(a):X}..{max(a):X})")
    res=[]
    for k in C[0]:
        b=[c.get(k,0) for c in C]
        if len(set(b))<2: continue
        res.append((abs(corr(a,b)),k,min(b),max(b)))
    res.sort(reverse=True)
    for r in res[:5]: print(f"   r={r[0]:.4f} {r[1]} {r[2]:X}..{r[3]:X}")
