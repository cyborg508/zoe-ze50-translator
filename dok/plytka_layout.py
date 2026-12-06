# Rozmieszczenie na płytce 70x90 (PY-7*9), widok z góry, płytka poziomo.
# Kolumny 1..31 = nadruk A..Z, A'..E' (górna krawędź), rzędy 1..26 = A..Z (prawa krawędź).
# mm: x = 6.9 + (c-1)*2.54, y = 3.25 + (r-1)*2.54, początek w lewym górnym rogu płytki.
import json, itertools, sys

P = 2.54
COLS = [chr(65 + i) for i in range(26)] + ["A'", "B'", "C'", "D'", "E'"]
ROWS = [chr(65 + i) for i in range(26)]
def ci(s): return COLS.index(s) + 1
def ri(s): return ROWS.index(s) + 1
def xc(c): return 6.9 + (c - 1) * P
def yr(r): return 3.25 + (r - 1) * P
def H(s):
    """'L,M' -> (col, row)"""
    a, b = s.split(',')
    return (ci(a), ri(b))

parts = []
def add(**kw):
    kw.setdefault('side', 'top'); kw.setdefault('h', 5); parts.append(kw); return kw

def axial(ref, label, a, b, body_len, body_d, names=('1', '2'), kind='res', h=None, group=None):
    (c1, r1), (c2, r2) = H(a), H(b)
    x1, y1, x2, y2 = xc(c1), yr(r1), xc(c2), yr(r2)
    cx, cy = (x1 + x2) / 2, (y1 + y2) / 2
    if r1 == r2: body = [cx - body_len / 2, cy - body_d / 2, cx + body_len / 2, cy + body_d / 2]
    else: body = [cx - body_d / 2, cy - body_len / 2, cx + body_d / 2, cy + body_len / 2]
    return add(id=ref, ref=ref, label=label, kind=kind, pins=[(c1, r1, names[0]), (c2, r2, names[1])],
               body=body, h=h or body_d, group=group)

def radial(ref, label, a, b, w, d, names=('1', '2'), kind='cap', h=6, group=None):
    (c1, r1), (c2, r2) = H(a), H(b)
    x1, y1, x2, y2 = xc(c1), yr(r1), xc(c2), yr(r2)
    cx, cy = (x1 + x2) / 2, (y1 + y2) / 2
    if r1 == r2: body = [cx - w / 2, cy - d / 2, cx + w / 2, cy + d / 2]
    else: body = [cx - d / 2, cy - w / 2, cx + d / 2, cy + w / 2]
    return add(id=ref, ref=ref, label=label, kind=kind, pins=[(c1, r1, names[0]), (c2, r2, names[1])],
               body=body, h=h, group=group)

# ---------------- moduły ----------------
# ESP32-C6 Waveshare 55 x 25,36; piny 2x16, rzędy co 9 otworów; USB-C w prawo, antena w lewo.
P1 = ['3V3', 'RST', 'G4', 'G5', 'G6', 'G7', 'G0', 'G1', 'G8', 'G10', 'G11', 'G2', 'G3', '5V', 'GND', 'NC']
P2 = ['GND', 'TX', 'RX', 'G15', 'G23', 'G22', 'G21', 'G20', 'G19', 'G18', 'G9', 'GND', 'G13', 'G12', 'GND', 'NC']
esp_pins = [(12 + i, 13, n) for i, n in enumerate(P1)] + [(12 + i, 4, n) for i, n in enumerate(P2)]
add(id='ESP', ref='ESP', label='ESP32-C6', sub='Waveshare DEV-KIT-N8', kind='module', pins=esp_pins,
    body=[xc(12) - 4.9, yr(4) - 1.25, xc(27) + 12.0, yr(13) + 1.25], h=12,
    extra={'usb': [xc(27) + 12.0 - 7.4, (yr(4) + yr(13)) / 2 - 4.5, xc(27) + 12.0 + 0.4, (yr(4) + yr(13)) / 2 + 4.5],
           'ant': [xc(12) - 4.9, yr(4) - 1.25, xc(12) - 4.9 + 7.0, yr(13) + 1.25]})

# KAmod microSD 20,41 x 21,75; 8 pinów w kolumnie H, gniazdo karty w GÓRĘ (przy CD; karta wsuwana od górnej krawędzi płytki).
# Kolejność od H·A sprawdzona na module 19.11: CD u góry, VCC (5V) na dole.
SDN = ['CD', 'DO', 'CLK', 'DI', 'CS', 'GND', '+3V3', 'VCC']
add(id='SD', ref='SD', label='microSD', sub='KAmodMicroSD', kind='module',
    pins=[(8, 1 + i, n) for i, n in enumerate(SDN)],
    body=[xc(8) + 1.3 - 20.41, yr(1) - 1.98, xc(8) + 1.3, yr(8) + 1.98], h=6,
    extra={'slot': [xc(8) + 1.3 - 20.41 + 3.5, yr(1) - 1.98 - 2.2, xc(8) + 1.3 - 3.5, yr(1) - 1.98 + 0.5]})

# KAmod CAN 27 x 10,5 pionowo: listwa (prosta, w dół) u góry w rzędzie O, szpilki CAN 1x2 ~18,3 mm niżej (rząd V).
def kamod(ref, label, c0):
    pins = [(c0, 15, 'TX'), (c0 + 1, 15, 'RX'), (c0 + 2, 15, 'GND'), (c0 + 3, 15, '3V3'),
            (c0 + 1, 22, 'CANH'), (c0 + 2, 22, 'CANL')]
    return add(id=ref, ref=ref, label=label, sub='KAmod SN65HVD230', kind='module', pins=pins,
               body=[xc(c0) - 1.44, yr(15) - 1.4, xc(c0 + 3) + 1.44, yr(15) - 1.4 + 27.0], h=8,
               extra={'chip': [xc(c0) + 0.3, yr(15) + 3.5, xc(c0 + 3) - 0.3, yr(15) + 8.5],
                      'jmp': [xc(c0 + 1) - 1.2, yr(15) + 13.0, xc(c0 + 1) + 1.2, yr(15) + 16.0]})
kamod('U2', 'U2 CAN BMS', ci('L'))
kamod('U1', 'U1 CAN AUTO', ci('Q'))

# TQ2-12V: widok z góry, obrócony tak, że piny 1/10 (cewka) są z lewej.
def tq2(ref, label, c0, r0):
    top = [10, 9, 8, 7, 6]; bot = [1, 2, 3, 4, 5]
    pins = [(c0 + i, r0, str(n)) for i, n in enumerate(top)] + [(c0 + i, r0 + 3, str(n)) for i, n in enumerate(bot)]
    cx = xc(c0 + 2); cy = (yr(r0) + yr(r0 + 3)) / 2
    return add(id=ref, ref=ref, label=label, sub='TQ2-12V', kind='relay', pins=pins,
               body=[cx - 7, cy - 4.5, cx + 7, cy + 4.5], h=5)
tq2('K1', 'K1 przelot CAN', ci('Z'), ri('O'))
tq2('K2', 'K2 120 Ω + stan', ci('Z'), ri('T'))

# ---------------- zasilanie (lewy dół) ----------------
axial('D1', '1N4007', 'A,U', 'E,U', 5.2, 2.7, names=('A', 'K'), kind='diode', group='pwr')
axial('D2', 'P6KE27A', 'A,W', 'F,W', 7.6, 3.6, names=('A', 'K'), kind='diode', group='pwr')
radial('C1', '100µ/50V', 'H,U', 'I,U', 8.0, 8.0, names=('+', '−'), kind='elko', h=12, group='pwr')
radial('F1', 'MF-R025', 'F,X', 'H,X', 7.4, 3.2, names=('1', '2'), kind='ptc', h=11, group='pwr')
add(id='PS', ref='PS', label='Pololu 5V', sub='D24V5F5 (pionowo)', kind='module',
    pins=[(2, 26, 'SHDN'), (3, 26, 'VIN'), (4, 26, 'GND'), (5, 26, 'VOUT')],
    body=[(xc(2) + xc(5)) / 2 - 5.1, yr(26) - 1.6, (xc(2) + xc(5)) / 2 + 5.1, yr(26) + 1.6], h=13, group='pwr')

# ---------------- wejścia KL15 i S1 (lewa strona pod ESP) ----------------
axial('R1', '27k', 'B,P', 'E,P', 6.0, 2.3, group='kl15')
axial('R2', '10k', 'F,N', 'F,Q', 6.0, 2.3, group='kl15')
axial('Z1', 'BZX55C3V3', 'G,N', 'G,Q', 3.8, 1.9, names=('A', 'K'), kind='diode', group='kl15')
radial('C2', '100n', 'H,N', 'H,O', 5.0, 3.0, group='kl15', h=5)
axial('R3', '1k', 'B,R', 'E,R', 6.0, 2.3, group='s1')
axial('R4', '10k', 'J,O', 'J,R', 6.0, 2.3, group='s1')
radial('C3', '100n', 'H,Q', 'H,R', 5.0, 3.0, group='s1', h=5)

# ---------------- prawa strona: pull-upy, STAN, Rs ----------------
axial('R5', '10k', 'W,O', 'W,R', 6.0, 2.3, group='can')     # pull-up TX AUTO
axial('R6', '10k', 'X,O', 'X,R', 6.0, 2.3, group='can')     # pull-up TX BMS
axial('R7', '1k', 'V,O', 'V,R', 6.0, 2.3, group='can')      # STBY -> Rs obu modułów
axial('R8', '10k', 'V,S', 'V,V', 6.0, 2.3, group='stan')    # pull-up STAN
radial('C4', '100n', 'X,S', 'X,T', 5.0, 3.0, group='stan', h=5)

# ---------------- przekaźniki: tranzystor, dioda, terminator ----------------
axial('R9', '120', "A',S", "D',S", 6.0, 2.3, group='rel')
add(id='Q1', ref='Q1', label='BC337', kind='to92', pins=[(ci("C'"), ri('Y'), 'C'), (ci("D'"), ri('Y'), 'B'), (ci("E'"), ri('Y'), 'E')],
    body=[xc(ci("D'")) - 2.3, yr(ri('Y')) - 1.85, xc(ci("D'")) + 2.3, yr(ri('Y')) + 1.85], h=5, group='rel')
axial('R10', '1k', 'X,X', "A',X", 6.0, 2.3, group='rel')
axial('R11', '10k', 'X,Z', "A',Z", 6.0, 2.3, group='rel')
axial('D3', '1N4148', 'Z,O', 'Z,R', 3.8, 1.9, names=('A', 'K'), kind='diode', group='rel').update(side='bottom')
axial('D4', '1N4148', 'Z,T', 'Z,W', 3.8, 1.9, names=('A', 'K'), kind='diode', group='rel').update(side='bottom')
radial('C5', '100n', 'N,O', 'O,O', 5.0, 3.0, group='can', h=5).update(side='bottom')
radial('C6', '100n', 'S,O', 'T,O', 5.0, 3.0, group='can', h=5).update(side='bottom')

# ---------------- kontrolki pulpitu (pasek nad ESP) ----------------
add(id='Q3', ref='Q3', label='BC337', kind='to92', pins=[(ci('L'), 2, 'C'), (ci('M'), 2, 'B'), (ci('N'), 2, 'E')],
    body=[xc(ci('M')) - 2.3, yr(2) - 1.85, xc(ci('M')) + 2.3, yr(2) + 1.85], h=5, group='led')
add(id='Q2', ref='Q2', label='BC337', kind='to92', pins=[(ci('R'), 2, 'E'), (ci('S'), 2, 'B'), (ci('T'), 2, 'C')],
    body=[xc(ci('S')) - 2.3, yr(2) - 1.85, xc(ci('S')) + 2.3, yr(2) + 1.85], h=5, group='led')
def standing(ref, label, top, bot, group):
    (c1, r1), (c2, r2) = H(top), H(bot)
    return add(id=ref, ref=ref, label=label, kind='res', pins=[(c1, r1, '1'), (c2, r2, '2')],
               body=[xc(c1) - 1.2, yr(r1) - 1.2, xc(c1) + 1.2, yr(r1) + 1.2], h=10, group=group, standing=True)
standing('R12', '1k', 'O,B', 'O,C', 'led')
standing('R13', '1k', 'Q,B', 'Q,C', 'led')

# ---------------- słupki obudowy (otwory do rozwiercenia) ----------------
posts = [H('J,B'), H('V,B'), H('J,Y'), H('V,Y')]

# ---------------- pola krawędziowe ----------------
L = {'B': ('12V_LED', 'pulpit: + kontrolek'), 'C': ('S1', 'pulpit: przełącznik S1'), 'D': ('GND', 'pulpit: masa (drugi biegun S1)'),
     'E': ('ZIEL', 'pulpit: katoda zielonej'), 'F': ('CZERW', 'pulpit: katoda czerwonej'), 'G': ('REL_C', 'pulpit: katoda żółtej'),
     'I': ('P1', 'pin 1 KL30 — przelot'), 'J': ('P5', 'pin 5 masa pakietu — przelot'), 'K': ('P7', 'pin 7 KL15 — przelot + odczep'),
     'L': ('P8', 'pin 8 — przelot'), 'M': ('P10', 'pin 10 — przelot'),
     'O': ('GND', 'ekran kabla CAN (wiązka)'), 'P': ('CANH_A', 'pin 6 CAN-H z wiązki'), 'Q': ('CANL_A', 'pin 12 CAN-L z wiązki'),
     'U': ('12V_IN', '+12 V z aku (bezpiecznik 1 A)'), 'V': ('GND', 'masa karoserii')}
R = {'I': ('P1', 'pin 1 KL30 — przelot'), 'J': ('P5', 'pin 5 — przelot'), 'K': ('P7', 'pin 7 KL15 — przelot'),
     'L': ('P8', 'pin 8 — przelot'), 'M': ('P10', 'pin 10 — przelot'),
     'O': ('GND', 'ekran kabla CAN (pakiet)'), 'P': ('CANH_P', 'pin 6 CAN-H do pakietu'), 'Q': ('CANL_P', 'pin 12 CAN-L do pakietu'),
     'R': ('CANH_B', 'X — CAN-H BMS (z pakietu, kończy się na U2)'), 'S': ('CANL_B', 'Y — CAN-L BMS (z pakietu, kończy się na U2)')}

# ---------------- trasy przelotów od spodu ----------------
# Mostki przy krawędziach w rzędach I–M, a dolne piny ESP leżą w rzędzie M (kolumny L…A′).
# Pod ESP przewody idą dwa rzędy wyżej (G–K): skok w kolumnach I→K przed ESP i B′→D′ za nim.
PASS_ROWS = {'P1': ('I', 'G'), 'P5': ('J', 'H'), 'P7': ('K', 'I'), 'P8': ('L', 'J'), 'P10': ('M', 'K')}
routes = {n: [[1, ri(e)], [ci('I'), ri(e)], [ci('K'), ri(u)], [ci("B'"), ri(u)], [ci("D'"), ri(e)], [31, ri(e)]]
          for n, (e, u) in PASS_ROWS.items()}

# ---------------- połączenia: sieć -> lista punktów ----------------
def pin(ref, name):
    for p in parts:
        if p['ref'] == ref:
            for c, r, n in p['pins']:
                if n == name: return [c, r]
    raise KeyError((ref, name))
def esp(n, row=None):
    for c, r, nn in parts[0]['pins']:
        if nn == n and (row is None or r == row): return [c, r]
    raise KeyError(n)
def padL(r): return ['L', ri(r)]
def padR(r): return ['R', ri(r)]

nets = {
  '12V_IN': ('pow', [padL('U'), pin('D1', 'A')]),
  '12V_F':  ('pow', [pin('D1', 'K'), pin('C1', '+'), pin('D2', 'K'), pin('F1', '1'), pin('PS', 'VIN')]),
  '12V_LED': ('pow', [pin('F1', '2'), pin('K1', '1'), pin('K2', '1'), pin('D3', 'K'), pin('D4', 'K'), padL('B')]),
  '5V':     ('pow', [pin('PS', 'VOUT'), pin('SD', 'VCC'), esp('5V')]),
  '3V3':    ('pow', [esp('3V3'), pin('U2', '3V3'), pin('U1', '3V3'), pin('R4', '1'), pin('R5', '2'), pin('R6', '2'), pin('R8', '1')]),
  'GND':    ('gnd', [padL('V'), pin('D2', 'A'), pin('C1', '−'), pin('PS', 'GND'), esp('GND', 13), esp('GND', 4),
                     pin('U2', 'GND'), pin('U1', 'GND'), pin('SD', 'GND'), pin('R2', '1'), pin('Z1', 'A'), pin('C2', '1'),
                     pin('C3', '2'), pin('C4', '2'), pin('C5', '1'), pin('C6', '1'), pin('K2', '2'), pin('Q1', 'E'),
                     pin('R11', '1'), pin('Q2', 'E'), pin('Q3', 'E'), padL('D'), padL('O'), padR('O')]),
  'CANH_A': ('can', [padL('P'), pin('U1', 'CANH'), pin('K1', '8'), pin('K2', '8')]),
  'CANL_A': ('can', [padL('Q'), pin('U1', 'CANL'), pin('K1', '3'), pin('R9', '2')]),
  'CANH_P': ('can', [pin('K1', '7'), padR('P')]),
  'CANL_P': ('can', [pin('K1', '4'), padR('Q')]),
  'TERM':   ('can', [pin('K2', '9'), pin('R9', '1')]),
  'CANH_B': ('can', [pin('U2', 'CANH'), padR('R')]),
  'CANL_B': ('can', [pin('U2', 'CANL'), padR('S')]),
  'P1':  ('pass', [padL('I'), padR('I')]),
  'P5':  ('pass', [padL('J'), padR('J')]),
  'P7':  ('pass', [padL('K'), padR('K'), pin('R1', '1')]),
  'P8':  ('pass', [padL('L'), padR('L')]),
  'P10': ('pass', [padL('M'), padR('M')]),
  'TX_A': ('sig', [esp('G2'), pin('U1', 'TX'), pin('R5', '1')]),
  'RX_A': ('sig', [esp('G3'), pin('U1', 'RX')]),
  'TX_B': ('sig', [esp('G10'), pin('U2', 'TX'), pin('R6', '1')]),
  'RX_B': ('sig', [esp('G11'), pin('U2', 'RX')]),
  'STBY': ('sig', [esp('G5'), pin('R7', '1')]),
  'RS':   ('sig', [pin('R7', '2'), ['U1', 'Rs'], ['U2', 'Rs']]),
  'SD_CS':   ('sig', [esp('G18'), pin('SD', 'CS')]),
  'SD_SCK':  ('sig', [esp('G19'), pin('SD', 'CLK')]),
  'SD_MOSI': ('sig', [esp('G20'), pin('SD', 'DI')]),
  'SD_MISO': ('sig', [esp('G21'), pin('SD', 'DO')]),
  'KL15':  ('sig', [pin('R1', '2'), pin('R2', '2'), pin('Z1', 'K'), pin('C2', '2'), esp('G0')]),
  'S1':    ('sig', [padL('C'), pin('R3', '1')]),
  'S1_IN': ('sig', [pin('R3', '2'), pin('R4', '2'), pin('C3', '1'), esp('G6')]),
  'STAN':  ('sig', [pin('K2', '3'), pin('R8', '2'), pin('C4', '1'), esp('G4')]),
  'REL':   ('sig', [esp('G1'), pin('R10', '1')]),
  'Q1B':   ('sig', [pin('R10', '2'), pin('R11', '2'), pin('Q1', 'B')]),
  'REL_C': ('rel', [pin('Q1', 'C'), pin('K1', '10'), pin('K2', '10'), pin('D3', 'A'), pin('D4', 'A'), padL('G')]),
  'ZIEL_B': ('sig', [esp('G22'), pin('R13', '2')]),
  'ZIEL_Q': ('sig', [pin('R13', '1'), pin('Q2', 'B')]),
  'CZ_B':   ('sig', [esp('G23'), pin('R12', '2')]),
  'CZ_Q':   ('sig', [pin('R12', '1'), pin('Q3', 'B')]),
  'ZIEL':  ('rel', [pin('Q2', 'C'), padL('E')]),
  'CZERW': ('rel', [pin('Q3', 'C'), padL('F')]),
}

# ---------------- kontrola ----------------
errs = []
occ = {}
for p in parts:
    for c, r, n in p['pins']:
        if not (1 <= c <= 31 and 1 <= r <= 26): errs.append(f"{p['ref']}.{n} poza siatką {c},{r}")
        key = (c, r)
        if key in occ and not (p['side'] == 'bottom' or occ[key][2] == 'bottom'):
            errs.append(f"otwór {COLS[c-1]}{ROWS[r-1]} zajęty: {occ[key][0]}.{occ[key][1]} i {p['ref']}.{n}")
        occ.setdefault(key, (p['ref'], n, p['side']))
for p in parts:
    x0, y0, x1, y1 = p['body']
    if x0 < 0.3 or y0 < 0.3 or x1 > 89.7 or y1 > 69.7: errs.append(f"{p['ref']} wystaje poza płytkę {[round(v,1) for v in p['body']]}")
for a, b in itertools.combinations([p for p in parts if p['side'] == 'top'], 2):
    ax0, ay0, ax1, ay1 = a['body']; bx0, by0, bx1, by1 = b['body']
    ox = min(ax1, bx1) - max(ax0, bx0); oy = min(ay1, by1) - max(ay0, by0)
    if ox > 0.05 and oy > 0.05: errs.append(f"kolizja {a['ref']} / {b['ref']} ({ox:.1f}×{oy:.1f} mm)")
for (c, r) in posts:
    px, py = xc(c), yr(r)
    if (c, r) in occ: errs.append(f"słupek na zajętym otworze {COLS[c-1]}{ROWS[r-1]}")
    for p in parts:
        x0, y0, x1, y1 = p['body']
        dx = max(x0 - px, 0, px - x1); dy = max(y0 - py, 0, py - y1)
        if p['side'] == 'top' and (dx * dx + dy * dy) ** .5 < 3.0: errs.append(f"łeb wkręta {COLS[c-1]}{ROWS[r-1]} dotyka {p['ref']}")
    for (cc, rr), (ref, n, side) in occ.items():
        if ((xc(cc) - px) ** 2 + (yr(rr) - py) ** 2) ** .5 < 3.4: errs.append(f"słupek {COLS[c-1]}{ROWS[r-1]} przy lucie {ref}.{n}")
for (c, r), (ref, n, side) in occ.items():
    if r == 14 and ref not in ('R2', 'Z1', 'C2'): errs.append(f"lut na szynie GND (rząd N): {ref}.{n}")
used = set()
for k, (g, pts) in nets.items():
    for q in pts:
        if isinstance(q[0], int): used.add(tuple(q))
skip = {('K1', n) for n in '245679'} | {('K2', n) for n in '4567'} | {('SD', '+3V3'), ('SD', 'CD'), ('PS', 'SHDN')}
for p in parts:
    if p['ref'] == 'ESP': continue
    for c, r, n in p['pins']:
        if (c, r) not in used and (p['ref'], n) not in skip:
            errs.append(f"niepodłączony pin {p['ref']}.{n} ({COLS[c-1]}{ROWS[r-1]})")
# przelot 0,5 mm² (Ø ok. 1,6) a lut (Ø ok. 2): oś przewodu co najmniej 2,2 mm od środka każdego lutu
def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0, min(1, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return ((px - ax - t * dx) ** 2 + (py - ay - t * dy) ** 2) ** .5
for n, rt in routes.items():
    pts = [(xc(c), yr(r)) for c, r in rt]
    for (c, r), (ref, nn, side) in occ.items():
        d = min(seg_dist(xc(c), yr(r), *pts[i], *pts[i + 1]) for i in range(len(pts) - 1))
        if d < 2.2: errs.append(f"przelot {n} {d:.1f} mm od lutu {ref}.{nn} {COLS[c-1]}{ROWS[r-1]}")
    for (c, r) in posts:
        d = min(seg_dist(xc(c), yr(r), *pts[i], *pts[i + 1]) for i in range(len(pts) - 1))
        if d < 4.0: errs.append(f"przelot {n} {d:.1f} mm od słupka {COLS[c-1]}{ROWS[r-1]}")
print('\n'.join(errs) if errs else 'OK — brak kolizji')

json.dump({'parts': parts, 'posts': posts, 'padsL': L, 'padsR': R, 'nets': nets, 'routes': routes, 'cols': COLS, 'rows': ROWS},
          open(sys.argv[1] if len(sys.argv) > 1 else 'layout.json', 'w'), ensure_ascii=False)
