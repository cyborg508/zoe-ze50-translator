import sys,math,collections
from wczytaj import *
fr=czytaj(sys.argv[1]); binw=float(sys.argv[2]) if len(sys.argv)>2 else 2
I0=lambda d: ((((d[4]&0x7F)<<8)|d[5])-16000)/32
I155=lambda d: ((((d[1]&15)<<8)|d[2]))*0.25-500
bins=collections.OrderedDict()
last0f8=None; err=collections.Counter(); hist=[]
for t,ch,i,d in fr:
    b=int(t//binw)*binw
    if ch=='can1' and i=='0F8' and d[2]!=0xFF:
        x=I0(d); bins.setdefault(b,{}).setdefault('b',[]).append(x); hist.append((t,x)); last0f8=d
    if ch=='can0' and i=='155' and d[0]!=0xFF:
        y=I155(d); bins.setdefault(b,{}).setdefault('a',[]).append(y)
        # porownaj z ostatnim 0F8
        if last0f8 is not None:
            x=I0(last0f8); err[round(y-math.floor(x*4)/4,2)]+=1
print("155 - floor4(0F8 ostatni):",err.most_common(8))
for b,v in bins.items():
    a=v.get('a',[0]); c=v.get('b',[0])
    if max(abs(min(c)),abs(max(c)))>12 or b%20==0:
        print(f"{b:7.0f}s  0F8 I min{min(c):7.1f} max{max(c):7.1f} śr{sum(c)/len(c):6.1f} | 155 I min{min(a):6.1f} max{max(a):6.1f}")
