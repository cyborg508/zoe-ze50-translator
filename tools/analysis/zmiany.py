import sys
from wczytaj import *
fr=czytaj(sys.argv[1]); ids=sys.argv[2].split(',')
prev={}
for t,ch,i,d in fr:
    k=ch+':'+i
    if k in ids or i in ids:
        h=d.hex().upper()
        if prev.get(k)!=h:
            print(f"{t:9.3f} {k:10} {h}  (było {prev.get(k)})"); prev[k]=h
