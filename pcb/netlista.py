# Netlista PCB wyliczona z prototypu (dok/src/layout.json) — ten sam schemat, inne rozmieszczenie.
# Wynik: CZESCI {ref: (biblioteka, footprint, wartość)} i SIECI {sieć: [(ref, pad), ...]}.
import json
import os

KAT = os.path.dirname(os.path.abspath(__file__))
LAYOUT = os.path.join(KAT, '..', 'dok', 'src', 'layout.json')
KICAD_FP = '/app/extensions/Library/Footprints/footprints'
ZOE = os.path.join(KAT, 'zoe.pretty')

# Footprint i numeracja padów dla rodzajów części z prototypu.
POL = 'Connector_Wire', 'SolderWire-0.75sqmm_1x01_D1.25mm_OD2.3mm'
CIENKI = 'Connector_Wire', 'SolderWire-0.5sqmm_1x01_D0.9mm_OD2.1mm'
FP = {
    'ESP': (ZOE, 'ESP32C6_Waveshare_DevKit'), 'SD': (ZOE, 'KAmod_MicroSD'),
    'U1': (ZOE, 'KAmod_CAN_SN65HVD230'), 'U2': (ZOE, 'KAmod_CAN_SN65HVD230'),
    'K1': (ZOE, 'Relay_Panasonic_TQ2'), 'K2': (ZOE, 'Relay_Panasonic_TQ2'),
    'PS': (ZOE, 'Pololu_D24V5F5_stojaco'), 'F1': (ZOE, 'Fuse_Bourns_MF-R025'),
    'D1': ('Diode_THT', 'D_DO-41_SOD81_P10.16mm_Horizontal'),
    'D2': ('Diode_THT', 'D_DO-15_P12.70mm_Horizontal'),
    'C1': ('Capacitor_THT', 'CP_Radial_D8.0mm_P3.50mm'),
}
RODZAJ_FP = {
    'res': ('Resistor_THT', 'R_Axial_DIN0207_L6.3mm_D2.5mm_P7.62mm_Horizontal'),
    'diode': ('Diode_THT', 'D_DO-35_SOD27_P7.62mm_Horizontal'),
    'cap': ('Capacitor_THT', 'C_Disc_D5.0mm_W2.5mm_P5.00mm'),
    'to92': ('Package_TO_SOT_THT', 'TO-92_Inline_Wide'),
}
# Nazwa pinu w prototypie -> numer padu footprintu (dla części dwu/trzypinowych z biblioteki KiCad).
PAD_NAZWA = {'A': '2', 'K': '1', '+': '1', '−': '2', 'C': '1', 'B': '2', 'E': '3'}

# Otwory na kable: (ref, opis na nadruku, pole prototypu, przekrój). Lewa krawędź prototypu = strona auta (W),
# prawa = pakiet (P). Na PCB wszystkie kable wchodzą jednym pasem przy lewej krawędzi.
KABLE = [
    ('J1', '+12V', ('L', 21), POL), ('J2', 'MASA', ('L', 22), POL),
    ('J3', 'LED+', ('L', 2), CIENKI), ('J4', 'S1', ('L', 3), CIENKI),
    ('J5', 'PUL-', ('L', 4), CIENKI), ('J6', 'ZIEL', ('L', 5), CIENKI),
    ('J7', 'CZER', ('L', 6), CIENKI), ('J8', 'ZOLT', ('L', 7), CIENKI),
    ('J9', '1', ('L', 9), POL), ('J10', '1', ('R', 9), POL),
    ('J11', '5', ('L', 10), POL), ('J12', '5', ('R', 10), POL),
    ('J13', '7', ('L', 11), POL), ('J14', '7', ('R', 11), POL),
    ('J15', '8', ('L', 12), POL), ('J16', '8', ('R', 12), POL),
    ('J17', '10', ('L', 13), POL), ('J18', '10', ('R', 13), POL),
    ('J19', 'CANH', ('L', 16), CIENKI), ('J20', 'CANH', ('R', 16), CIENKI),
    ('J21', 'CANL', ('L', 17), CIENKI), ('J22', 'CANL', ('R', 17), CIENKI),
    ('J23', 'EKR', ('L', 15), CIENKI), ('J24', 'EKR', ('R', 15), CIENKI),
    ('J25', 'X', ('R', 18), CIENKI), ('J26', 'Y', ('R', 19), CIENKI),
]


# Połączenia dodane na PCB ponad prototyp: pozostałe piny GND modułu ESP do masy (wewnętrznie i tak zwarte).
DODATKOWE = {'GND': [('ESP', '28'), ('ESP', '31')]}


def wczytaj():
    L = json.load(open(LAYOUT))
    czesci, przy_otworze = {}, {}
    for p in L['parts']:
        ref = p['ref']
        lib, fp = FP.get(ref) or RODZAJ_FP[p['kind']]
        czesci[ref] = (lib, fp, p.get('label', ''))
        for i, (c, r, n) in enumerate(p['pins']):
            if lib == ZOE and ref not in ('K1', 'K2'):
                num = str(i + 1)                      # własne footprinty: pady w kolejności pinów prototypu
            elif ref in ('K1', 'K2'):
                num = n                               # TQ2: numer = numer pinu przekaźnika
            else:
                num = PAD_NAZWA.get(n, n)
            przy_otworze.setdefault((c, r), []).append((ref, num))
    kabel_pola = {}
    for ref, opis, pole, fp in KABLE:
        czesci[ref] = (fp[0], fp[1], opis)
        kabel_pola[pole] = (ref, '1')
    sieci, bledy = {}, []
    for net, (_grupa, pts) in L['nets'].items():
        czl = []
        for q in pts:
            if q[0] in ('L', 'R'):
                if tuple(q) in kabel_pola:
                    czl.append(kabel_pola[tuple(q)])
                else:
                    bledy.append(f'{net}: pole {q} bez otworu kablowego')
            elif isinstance(q[0], str):               # ['U1', 'Rs']
                czl.append((q[0], '7'))
            elif (q[0], q[1]) in przy_otworze:
                czl += przy_otworze[(q[0], q[1])]
            else:
                bledy.append(f'{net}: otwór {q} bez pinu części')
        sieci[net] = sorted(set(czl))
    for net, czl in DODATKOWE.items():
        sieci[net] = sorted(set(sieci[net] + czl))
    return czesci, sieci, bledy


if __name__ == '__main__':
    cz, si, bl = wczytaj()
    print(len(cz), 'części,', len(si), 'sieci')
    for b in bl:
        print('BŁĄD', b)
    for n, m in si.items():
        print(f'{n:8s}', ' '.join(f'{r}.{p}' for r, p in m))
