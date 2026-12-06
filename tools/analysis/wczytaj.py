import re,collections
RX=re.compile(r'\((\d+\.\d+)\) (\S+) ([0-9A-Fa-f]+)#([0-9A-Fa-f]*)')
def czytaj(f):
    out=[]
    for line in open(f):
        m=RX.match(line)
        if m: out.append((float(m[1]),m[2],m[3].upper(),bytes.fromhex(m[4])))
    return out
import os
_R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "recordings")
F13 = os.path.join(_R, "s00013.log"); F14 = os.path.join(_R, "s00014_20261206-1910.log"); F15 = os.path.join(_R, "s00015_20261206-2003.log")
