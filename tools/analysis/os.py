import sys
from wczytaj import *
fr=czytaj(sys.argv[1]); krok=float(sys.argv[2]) if len(sys.argv)>2 else 5
last={}; nxt=None; c500=0; c79b=0
def g(k): return last.get(k)
def row(t):
    o=[f"{t:7.1f}"]
    d=g('can0:423'); o.append("423="+(d.hex().upper() if d else '-'))
    d=g('can0:155')
    if d: o.append(f"155:P{d[0]*0.3:4.1f}kW I{(((d[1]&15)<<8)|d[2])*0.25-500:6.1f}A soc{((d[4]<<8)|d[5])*0.0025:5.2f} b3={d[3]:02X} b67={d[6]:02X}{d[7]:02X} b1h={d[1]>>4:X}")
    d=g('can0:424')
    if d: o.append(f"424:{d[0]:02X}{d[1]:02X} rg{d[2]*0.5:4.1f} dis{d[3]*0.5:5.1f} t{d[4]-40}/{d[7]-40} soh{d[5]}")
    d=g('can1:0F8')
    if d: o.append(f"0F8:U{((d[2]<<8)|d[3])/80:6.1f} b456={d[4]:02X}{d[5]:02X}{d[6]:02X}")
    d=g('can1:4DB')
    if d: o.append(f"4DB:{((d[0]<<4)|(d[1]>>4))+1000}/{(((d[1]&15)<<8)|d[2])+1000}")
    o.append(f"500:{c500} 79B:{c79b}")
    print(" ".join(o))
for t,ch,i,d in fr:
    last[ch+':'+i]=d
    if i=='500': c500+=1
    if i=='79B': c79b+=1
    if nxt is None: nxt=t+krok
    if t>=nxt:
        row(t); nxt+=krok
row(t)
