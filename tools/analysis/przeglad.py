import sys,collections,statistics
from wczytaj import *
fr=czytaj(sys.argv[1])
g=collections.defaultdict(list)
for t,ch,i,d in fr: g[(ch,i)].append((t,d))
for k in sorted(g,key=lambda k:(k[0],int(k[1],16))):
    L=g[k]; ts=[t for t,_ in L]
    dts=[b-a for a,b in zip(ts,ts[1:])]
    med=statistics.median(dts) if dts else 0
    dl=set(len(d) for _,d in L)
    n=max(dl)
    var=[]
    for b in range(n):
        vals=set(d[b] for _,d in L if len(d)>b)
        var.append(len(vals))
    distinct=len(set(d for _,d in L))
    ex=collections.Counter(d.hex().upper() for _,d in L).most_common(3)
    print(f"{k[0]} {k[1]:>8} n={len(L):6} per={med*1000:7.1f}ms dlc={sorted(dl)} distinct={distinct:5} var/bajt={var}")
    print("      top:",", ".join(f"{h}×{c}" for h,c in ex), "| first:",L[0][1].hex().upper(),"last:",L[-1][1].hex().upper())
