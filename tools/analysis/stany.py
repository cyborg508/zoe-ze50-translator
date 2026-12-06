import sys
from wczytaj import *
fr=czytaj(sys.argv[1]); spec=sys.argv[2]  # np. can0:423:0-6
rules=[]
for s in spec.split(','):
    ch,i,rng=s.split(':'); a,b=map(int,rng.split('-')); rules.append((ch,i,a,b))
prev={}; t500=[]
for t,ch,i,d in fr:
    for c,ii,a,b in rules:
        if ch==c and i==ii:
            v=d[a:b+1].hex().upper()
            if prev.get((c,ii,a,b))!=v:
                print(f"{t:9.3f} {c}:{ii}[{a}-{b}] {v}"); prev[(c,ii,a,b)]=v
