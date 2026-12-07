# Lista części (BOM) z netlisty: oznaczenia pogrupowane po wartości i footprincie. Użycie: python3 pcb/bom.py > BOM.csv
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import netlista  # noqa: E402

cz, _, _ = netlista.wczytaj()
grupy = {}
for ref, (_lib, fp, wart) in cz.items():
    if ref.startswith('J'):
        continue
    grupy.setdefault((wart, fp), []).append(ref)


def klucz(r):
    return (r.rstrip('0123456789'), int(''.join(c for c in r if c.isdigit()) or 0))


print('ilosc;oznaczenia;wartosc;footprint')
for (wart, fp), refs in sorted(grupy.items(), key=lambda g: klucz(sorted(g[1], key=klucz)[0])):
    refs.sort(key=klucz)
    print(f'{len(refs)};{" ".join(refs)};{wart};{fp}')
print(f'{sum(1 for r in cz if r.startswith("J"))};J1-J26;otwory na przewody;SolderWire 0.5/0.75 mm2')
