import math
from wczytaj import *
exec(open('koreluj.py').read().split("T=[tg(r)")[0].replace("fr=czytaj(F14)","fr=[x for x in czytaj(F14) if x[0]>600]"))
T=[tg(r)['soc155'] for r in rows]; C=[cands(r) for r in rows]
def corr(a,b):
    n=len(a); ma=sum(a)/n; mb=sum(b)/n
    va=sum((x-ma)**2 for x in a); vb=sum((y-mb)**2 for y in b)
    return 0 if va==0 or vb==0 else sum((x-ma)*(y-mb) for x,y in zip(a,b))/math.sqrt(va*vb)
res=[]
for k in C[0]:
    b=[c.get(k,0) for c in C]
    if len(set(b))<3: continue
    res.append((corr(T,b),k,b[0],b[-1],min(b),max(b)))
res.sort(key=lambda r:-abs(r[0]))
print("soc155",T[0],T[-1],T[0]*0.0025,T[-1]*0.0025)
for r in res[:15]: print(f" r={r[0]:+.4f} {r[1]:18} first {r[2]} last {r[3]}  min {r[4]} max {r[5]}")
