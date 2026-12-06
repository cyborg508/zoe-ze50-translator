# Kroki montażu płytki rejestratora — generowane z layout.json (otwory biorą się z układu).
import json, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

L = json.load(open('layout.json'))
COLS, ROWS = L['cols'], L['rows']
def hn(c, r): return COLS[c - 1].replace("'", '′') + '·' + ROWS[r - 1]
def ci(s): return COLS.index(s.replace('′', "'")) + 1
def ri(s): return ROWS.index(s) + 1
def at(s):
    a, b = s.split('·'); return (ci(a), ri(b))
PARTS = {p['ref']: p for p in L['parts']}
def P(ref, pin):
    for c, r, n in PARTS[ref]['pins']:
        if n == pin: return (c, r)
    raise KeyError((ref, pin))

holeNet, holeWho = {}, {}
for n, (g, pts) in L['nets'].items():
    for q in pts:
        if isinstance(q[0], int): holeNet.setdefault((q[0], q[1]), n)
for p in L['parts']:
    for c, r, n in p['pins']: holeWho.setdefault((c, r), f"{p['ref']}.{n}")
for side, pads in (('L', L['padsL']), ('R', L['padsR'])):
    for row, (net, _) in pads.items():
        c = 1 if side == 'L' else 31; r = ri(row)
        holeNet.setdefault((c, r), net); holeWho.setdefault((c, r), f"mostek pola {row}")

def name(pt):
    if pt[0] in ('L', 'R'): return f"pole {ROWS[pt[1]-1]} ({'lewe' if pt[0] == 'L' else 'prawe'})"
    return hn(*pt)

TYPES = {'most': 'mostek z odciętej nóżki', 'kynar': 'Kynar 30 AWG', 'para': 'Kynar ze skręconej pary',
         'w025': 'żyła 0,25 mm² (z kabla LiYY)', 'w05': 'przewód 0,5 mm²', 'goly': 'goły drut cynowany', 'noga': 'zagięta nóżka elementu'}

steps, STAGES = [], []
stage = None
def st(key, title, intro, need=''):
    global stage
    stage = key; STAGES.append({'key': key, 'title': title, 'intro': intro, 'need': need})

def add(kind, title, text, check='', side='', part=None, wire=None, holes=(), photo=False):
    steps.append({'id': f"{stage}-{sum(1 for s in steps if s['stage'] == stage) + 1:02d}", 'stage': stage, 'kind': kind, 'title': title,
                  'text': text, 'check': check, 'side': side, 'part': part, 'wire': wire, 'holes': [list(h) for h in holes], 'photo': photo})

def neigh(pt, net):
    if pt[0] in ('L', 'R'): return []
    c, r = pt; out = []
    for dc, dr in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        q = (c + dc, r + dr); n2 = holeNet.get(q)
        if n2 and n2 != net and q in holeWho: out.append(f"{hn(*q)} ({holeWho[q]})")
    return out[:2]

def wire(a, b, t, net, title=None, text='', route='', check=None, side='bottom', photo=False, via=()):
    na, nb = name(a), name(b)
    body = f"{TYPES[t][0].upper() + TYPES[t][1:]}{' od spodu' if side == 'bottom' else ' od góry'}: z {na} do {nb}."
    if route: body += ' ' + route
    if text: body += ' ' + text
    if check is None:
        nn = list(dict.fromkeys([*neigh(a, net), *neigh(b, net)]))
        check = f"Omomierz: {na} ↔ {nb} = 0 Ω." + (' Bez zwarcia z sąsiadami: ' + ', '.join(nn) + '.' if nn else '')
    add('wire', title or f"{na} → {nb}", body, check, side, wire={'a': list(a), 'b': list(b), 't': t, 'net': net, 'via': [list(v) for v in via]},
        holes=[p for p in (a, b) if p[0] not in ('L', 'R')], photo=photo)

def bridge(side, row, net, photo=False):
    r = ri(row); c = 1 if side == 'L' else 31
    wire((side, r), (c, r), 'most', net, title=f"Mostek: pole {row} {'lewe' if side == 'L' else 'prawe'} → {hn(c, r)}",
         text=f"Odetnij ~7 mm nóżki, włóż w {hn(c, r)} od góry, połóż na polu {row}, przylutuj na polu i od spodu w otworze.",
         check=f"Omomierz: pole {row} ↔ {hn(c, r)} = 0 Ω; pole {row} ↔ sąsiednie pola = przerwa.", side='top', photo=photo)

def mount(ref, title, text, check='', side='top', photo=False):
    add('mount', title, text, check, side, part=ref, holes=[(c, r) for c, r, n in PARTS[ref]['pins']], photo=photo)
def note(title, text, check='', photo=False, side='', holes=()):
    add('note', title, text, check, side, holes=holes, photo=photo)
def photo(title, text, side=''):
    add('photo', title, text, '', side, photo=True)
pin = P
def BUS(c): return (c, 14)

# ======================================================================
st('E0', 'Przygotowanie modułów', 'Bez płytki. Przygotowujesz moduły tak, żeby dało się je wlutować na płasko.',
   'lutownica, odsysacz albo plecionka, prosta listwa goldpin, Kynar, omomierz, zapasowa płytka jako przyrząd')
for u in ('U1', 'U2'):
    side = 'auta' if u == 'U1' else 'BMS'
    note(f'{u}: zworka 120R', f'Moduł KAmod CAN strony {side}. Zmierz CANH–CANL na module ze zworką „120R”, potem zdejmij zworkę i zmierz jeszcze raz. Zworkę odłóż.',
         'Ze zworką ok. 120 Ω, bez zworki dużo więcej (kilkanaście kΩ albo więcej).')
    note(f'{u}: wylutuj złącze Phoenix', 'Zielone złącze śrubowe na końcu modułu: dwie nóżki, odsysacz albo plecionka. Nie będzie potrzebne.',
         'Oba otwory czyste, ścieżki całe.')
    note(f'{u}: wylutuj listwę kątową', 'Przetnij plastik listwy 1×4 obcinaczkami, potem wyjmuj szpilki po jednej i oczyść 4 otwory.',
         'Cztery otwory czyste (3.3V, GND, RX, TX).')
    note(f'{u}: wlutuj prostą listwę 1×4', 'Odetnij 4 piny z prostej listwy. Wstaw je w zapasową płytkę uniwersalną, połóż moduł na wierzchu (plastik listwy pod modułem, długie piny w dół) i lutuj od góry modułu. Tak piny wyjdą równo.',
         'Piny prostopadle do modułu; między sąsiednimi pinami przerwa.')
    note(f'{u}: drut do Rs', 'Przylutuj ok. 8 cm Kynaru do nóżki 8 układu SN65HVD230 (nóżka 1 ma kropkę, 8 leży naprzeciw niej po drugiej stronie) albo do górnego końca rezystora 10k przy tej nóżce. Drugi koniec zostaw luźno.',
         'Omomierz: koniec Kynaru ↔ pin GND modułu ≈ 10 kΩ. Inna wartość = zły punkt.')
for k in ('K1', 'K2'):
    note(f'{k}: sprawdź przekaźnik', 'TQ2-12V. Znajdź znacznik na obudowie (przy pinach 1 i 10) i zaznacz markerem pin 1. Patrząc od spodu: górny rząd 1-2-3-4-5, dolny 10-9-8-7-6.',
         'Omomierz: 1–10 ≈ 1030 Ω (cewka); 3–4 = 0 Ω i 8–7 = 0 Ω (styki NC); 3–2 i 8–9 = przerwa (NO).')
note('SD: nadruk pinów', 'Odczytaj kolejność pinów z nadruku modułu microSD. Projekt (sprawdzone na module 19.11): od strony gniazda karty CD, DO, CLK, DI, CS, GND, 3V3, 5V; CD wchodzi w H·A, 5V w H·H. Jeśli moduł nie ma listwy, wlutuj prostą 1×8 tak jak w U1 (piny w dół).',
     'Zdjęcie nadruku. Jeśli kolejność jest odwrotna, poprawię rysunek przed lutowaniem.', photo=True)
note('Pololu: piny', 'Odczytaj nadruk od spodu przetwornicy (SHDN, VIN, GND, VOUT). Wlutuj 4 proste piny i zegnij je razem o 90° tuż przy plastiku: przetwornica ma stać pionowo.',
     'Zdjęcie nadruku i zgiętych pinów.', photo=True)
note('ESP: listwy', 'Jeśli ESP nie ma wlutowanych listew: 2×16 prostych pinów, ta sama sztuczka z zapasową płytką (moduł na wierzchu, lutujesz od góry).',
     'Wszystkie 32 piny równo, na module nic nie zwiera.')
photo('Przymiarka bez lutowania', 'Włóż w płytkę (bez lutowania) ESP, SD, U1, U2, K1 i K2 dokładnie wg rysunku. Zdjęcie z góry i od spodu, czekasz na OK. Sprawdzę, czy szpilki CAN modułów trafiają w rząd V i czy nic nie koliduje.')

# ======================================================================
st('E1', 'Mechanika', 'Otwory na słupki obudowy, zanim cokolwiek zostanie wlutowane.', 'obudowa KM-178G, wiertła 2,5 i 3,5, 4 wkręty 2,9 mm')
note('Przyłóż płytkę do obudowy', 'Pusta płytka na wewnętrznych słupkach KM-178G, dłuższym bokiem wzdłuż, krawędzią z napisem PY-7*9 do ściany z dławikami. Zaznacz markerem otwory nad czterema słupkami.',
     'Znaczniki wypadają na J·B, V·B, J·Y i V·Y. Jeśli gdzie indziej — zdjęcie i czekasz.', holes=[(10, 2), (22, 2), (10, 25), (22, 25)])
for h in ('J·B', 'V·B', 'J·Y', 'V·Y'):
    note(f'Rozwierć {h}', f'Otwór {h}: najpierw wiertło 2,5, potem 3,5. Zgratuj z obu stron.', 'Otwór okrągły, pola sąsiednich otworów nienaruszone.', holes=[at(h)])
note('Przykręć na próbę', 'Przykręć płytkę 4 wkrętami do słupków.', 'Płytka leży płasko, nie wygina się, nie dotyka ścianek. Odkręć.')

# ======================================================================
st('E2', 'Mostki i spód', 'Rzeczy, które później zasłonią moduły: mostki pól pod SD i pod końcem ESP, szyna masy i druty przelotów.',
   'odcięte nóżki elementów, goły drut cynowany ok. 0,6 mm, przewód 0,5 mm² (ok. 50 cm)')
for row, net in (('B', '12V_LED'), ('C', 'S1'), ('D', 'GND'), ('E', 'ZIEL'), ('F', 'CZERW'), ('G', 'REL_C'),
                 ('I', 'P1'), ('J', 'P5'), ('K', 'P7'), ('L', 'P8'), ('M', 'P10')):
    bridge('L', row, net)
for row, net in (('I', 'P1'), ('J', 'P5'), ('K', 'P7'), ('L', 'P8'), ('M', 'P10')):
    bridge('R', row, net)
photo('Zdjęcie mostków', 'Lewa i prawa krawędź z góry (16 mostków). Czekasz na OK.')
add('wire', 'Szyna masy A·N → E′·N', 'Goły drut od spodu wzdłuż rzędu N, po krawędziach pól (nie przez środek otworów). Przylutuj w A·N, E′·N i co kilka otworów: K·N, P·N, U·N, Z·N. Nie lutuj w F·N, G·N, H·N — tam wejdą nóżki R2, Z1 i C2.',
    'Omomierz: A·N ↔ E′·N = 0 Ω. Otwory F·N, G·N i H·N wolne.', 'bottom',
    wire={'a': [1, 14], 'b': [31, 14], 't': 'goly', 'net': 'GND', 'via': [[c, 14] for c in range(2, 31)]}, holes=[(1, 14), (31, 14)])
for row, pinno in (('I', '1'), ('J', '5'), ('K', '7'), ('L', '8'), ('M', '10')):
    r = ri(row); rt = L['routes'][f'P{pinno}']; u = ROWS[rt[2][1] - 1]
    wire((1, r), (31, r), 'w05', f'P{pinno}', title=f'Przelot pinu {pinno}: A·{row} → E′·{row}', via=[tuple(q) for q in rt[1:-1]],
         route=f'Trasa: od A·{row} prosto do I·{row}, w kolumnach I–K skos o dwa rzędy w górę do K·{u}, pod ESP prosto rzędem {u} do B′·{u}, '
               f'w kolumnach B′–D′ skos w dół do D′·{row} i do E′·{row}. Pod ESP przewód nie może leżeć w rzędzie M — tam są dolne piny ESP. '
               f'Na końcach odizoluj 4 mm, ocynuj i przylutuj do wystającego końca mostka w A·{row} i w E′·{row}.',
         check=f'Omomierz: pole {row} lewe ↔ pole {row} prawe = 0 Ω; ↔ szyna masy i ↔ poprzednie przeloty = przerwa.')
note('Przywiąż przeloty', 'Pięć przewodów przywiąż do płytki nitką albo Kynarem w czterech miejscach: przez F·K (przed ESP, rzędy I–M), P·I i Z·I (pod ESP, rzędy G–K) oraz C′·K (za ESP).',
     'Pod ESP przewody leżą w rzędach G–K: między najniższym (pin 10, rząd K) a pinami ESP w rzędzie M zostaje wolny rząd L. Żaden przewód nie dotyka pinów ESP ani lutów SD w kolumnie H.',
     side='bottom', holes=[at('F·K'), at('P·I'), at('Z·I'), at('C′·K')])
photo('Zdjęcie spodu', 'Spód płytki: szyna masy i pięć przelotów. Czekasz na OK.', side='bottom')

# ======================================================================
st('E3', 'ESP32-C6', 'Mikrokontroler. Na stole zasilasz go z USB laptopa, 12 V jeszcze niepotrzebne.', 'ESP z listwami, kabel USB-C, laptop z esptool')
mount('ESP', 'ESP: wlutuj moduł', 'USB-C w prawo, antena w lewo; piny w rzędach D (górny) i M (dolny), kolumny L…A′. Lutuj najpierw L·D i A′·M, sprawdź, czy moduł leży równo, potem pozostałe 30.',
      'Omomierz bez zasilania: 3V3 (L·M) ↔ GND (Z·M) i 5V (Y·M) ↔ GND ≠ 0 Ω.', photo=True)
note('ESP: wgraj firmware', 'USB do laptopa, 12 V niepodłączone. `esptool --chip esp32c6 write-flash 0x0 zoe-logger-pelny.bin` (plik z repo zoe-logger, katalog wydanie/). Konsola 115200.',
     'W konsoli `BOOT fw=0.1.1 … karta=BRAK`. Błędy CAN są teraz normalne.')

# ======================================================================
st('E4', 'Karta SD', 'Moduł karty i cztery linie SPI. Nadal z USB.', 'karta microSD sformatowana FAT32')
mount('SD', 'SD: wlutuj moduł', 'Piny w kolumnie H, rzędy A…H: CD w H·A, 5V w H·H, gniazdo karty w górę (do górnej krawędzi płytki). Lutuj H·A i H·H, sprawdź poziom, potem resztę.',
      'Omomierz: H·F (GND) ↔ H·H (5V) ≠ 0 Ω.', photo=True)
wire(pin('SD', 'CS'), pin('ESP', 'G18'), 'kynar', 'SD_CS', title='CS: H·E → U·D (GPIO18)')
wire(pin('SD', 'DI'), pin('ESP', 'G20'), 'kynar', 'SD_MOSI', title='DI: H·D → S·D (GPIO20)')
wire(pin('SD', 'CLK'), pin('ESP', 'G19'), 'kynar', 'SD_SCK', title='CLK: H·C → T·D (GPIO19)')
wire(pin('SD', 'DO'), pin('ESP', 'G21'), 'kynar', 'SD_MISO', title='DO: H·B → R·D (GPIO21)')
wire(pin('SD', 'GND'), (12, 4), 'kynar', 'GND', title='Masa SD: H·F → L·D (GND ESP)', route='Omiń słupek J·B: prowadź przez I·E, J·E, K·D.')
wire(pin('SD', 'VCC'), pin('ESP', '5V'), 'w025', '5V', title='VCC SD: H·H → Y·M (5V ESP)', route='Pod SD i pod ESP, w poprzek pasa przelotów.', photo=True)
note('Test karty', 'Karta w gniazdo, USB. Potem wpisz w `zoe.cfg` Wi‑Fi, hasło strony i `biurko = 1`, restart.',
     'Konsola: `karta=tak`; na karcie pojawia się `zoe.cfg` i `zdarzenia.txt`; po restarcie strona WWW otwiera się i pokazuje wolne miejsce.')

# ======================================================================
st('E5', 'Moduły CAN', 'U1 (auto) i U2 (BMS): zasilanie, TX/RX, podciągnięcia, Rs i pary CAN do pól. Na końcu test z CANable.',
   'CANable, rezystor 120 Ω luzem, krokodylki')
mount('U2', 'U2 (BMS): wlutuj moduł', 'Listwa w rzędzie O: TX L·O, RX M·O, GND N·O, 3V3 O·O. Szpilki CAN nad M·V (H) i N·V (L) — jeśli trafiają w otwory, wlutuj je też. Drut Rs przełóż na spód przez wolny otwór obok modułu.',
      'Omomierz: między sąsiednimi pinami listwy brak zwarcia.')
mount('U1', 'U1 (auto): wlutuj moduł', 'Listwa w rzędzie O: TX Q·O, RX R·O, GND S·O, 3V3 T·O; szpilki CAN nad R·V (H) i S·V (L). Drut Rs na spód.',
      'Jak przy U2.', photo=True)
wire(pin('ESP', '3V3'), pin('U2', '3V3'), 'kynar', '3V3', title='3V3: L·M → O·O (U2)')
wire(pin('U2', '3V3'), pin('U1', '3V3'), 'kynar', '3V3', title='3V3: O·O → T·O (U1)')
wire(pin('U2', 'GND'), BUS(14), 'most', 'GND', title='GND U2: N·O → N·N (szyna)', check='Omomierz: N·O ↔ A·N = 0 Ω.')
wire(pin('U1', 'GND'), BUS(19), 'most', 'GND', title='GND U1: S·O → S·N (szyna)', check='Omomierz: S·O ↔ A·N = 0 Ω.')
wire(pin('ESP', 'GND'), BUS(26), 'most', 'GND', title='GND ESP: Z·M → Z·N (szyna)', check='Omomierz: Z·M ↔ A·N = 0 Ω; L·M (3V3) ↔ A·N ≠ 0 Ω.')
mount('C5', 'C5 100 nF od spodu na U2', 'Ceramiczny 100 nF od spodu, nóżki przylutowane do pinów N·O (GND) i O·O (3V3) listwy U2.', 'Omomierz: N·O ↔ O·O ≠ 0 Ω.', side='bottom')
mount('C6', 'C6 100 nF od spodu na U1', 'Jak C5, na pinach S·O (GND) i T·O (3V3) listwy U1.', 'Omomierz: S·O ↔ T·O ≠ 0 Ω.', side='bottom')
wire(pin('ESP', 'G2'), pin('U1', 'TX'), 'kynar', 'TX_A', title='TX auta: W·M (GPIO2) → Q·O')
wire(pin('ESP', 'G3'), pin('U1', 'RX'), 'kynar', 'RX_A', title='RX auta: X·M (GPIO3) → R·O')
wire(pin('ESP', 'G10'), pin('U2', 'TX'), 'kynar', 'TX_B', title='TX BMS: U·M (GPIO10) → L·O')
wire(pin('ESP', 'G11'), pin('U2', 'RX'), 'kynar', 'RX_B', title='RX BMS: V·M (GPIO11) → M·O', photo=True)
mount('R5', 'R5 10k: W·O – W·R', 'Leżąco, pionowo wzdłuż kolumny W.', 'Omomierz: W·O ↔ W·R ≈ 10 kΩ.')
wire(pin('ESP', 'G2'), pin('R5', '1'), 'kynar', 'TX_A', title='R5 do TX auta: W·M → W·O', route='Nad gołą szyną masy (Kynar ma izolację).')
mount('R6', 'R6 10k: X·O – X·R', 'Leżąco, obok R5.', 'Omomierz: X·O ↔ X·R ≈ 10 kΩ.')
wire(pin('R6', '1'), pin('ESP', 'G10'), 'kynar', 'TX_B', title='R6 do TX BMS: X·O → U·M')
wire(pin('R5', '2'), pin('R6', '2'), 'most', '3V3', title='R5 z R6: W·R → X·R')
wire(pin('R5', '2'), pin('U1', '3V3'), 'kynar', '3V3', title='Podciągnięcia do 3V3: W·R → T·O', check='Omomierz: Q·O (TX auta) ↔ T·O ≈ 10 kΩ; L·O (TX BMS) ↔ T·O ≈ 10 kΩ.')
mount('R7', 'R7 1k: V·O – V·R', 'Leżąco wzdłuż kolumny V.', 'Omomierz: V·O ↔ V·R ≈ 1 kΩ.')
wire(pin('ESP', 'G5'), pin('R7', '1'), 'kynar', 'STBY', title='STBY: O·M (GPIO5) → V·O')
add('wire', 'Rs U1 → V·R', 'Drut Rs przylutowany wcześniej do U1: przytnij i przylutuj od spodu do V·R.', 'Omomierz: V·R ↔ masa (A·N) ≈ 10 kΩ (sam U1).', 'bottom',
    wire={'a': ['U1', 'Rs'], 'b': list(pin('R7', '2')), 't': 'kynar', 'net': 'RS'}, holes=[pin('R7', '2')])
add('wire', 'Rs U2 → V·R', 'Drut Rs z U2 do tego samego V·R.', 'Omomierz: V·R ↔ masa ≈ 5 kΩ (oba moduły równolegle).', 'bottom',
    wire={'a': ['U2', 'Rs'], 'b': list(pin('R7', '2')), 't': 'kynar', 'net': 'RS'}, holes=[pin('R7', '2')], photo=True)
for row, net in (('O', 'GND'), ('P', 'CANH_A'), ('Q', 'CANL_A')):
    bridge('L', row, net)
wire((1, 15), BUS(1), 'most', 'GND', title='Ekran lewy do masy: A·O → A·N', check='Omomierz: pole O lewe ↔ szyna masy = 0 Ω.')
for row, net in (('R', 'CANH_B'), ('S', 'CANL_B')):
    bridge('R', row, net)
note('Skręć pary Kynar', 'Dwie skręcone pary Kynaru (ok. 2 skręty na cm): 8 cm i 9 cm. W każdej parze jeden drut oznacz markerem jako H.', 'Pary równo skręcone.')
wire((1, 16), pin('U1', 'CANH'), 'para', 'CANH_A', title='CAN-H auta: pole P → R·V (U1 H)', route='Para 8 cm, drut H.')
wire((1, 17), pin('U1', 'CANL'), 'para', 'CANL_A', title='CAN-L auta: pole Q → S·V (U1 L)', route='Ta sama para, drugi drut.',
     check='Omomierz: pole P ↔ R·V = 0 Ω, pole Q ↔ S·V = 0 Ω, P ↔ Q = przerwa (zworka 120R zdjęta).')
wire(pin('U2', 'CANH'), (31, 18), 'para', 'CANH_B', title='X (BMS-H): M·V (U2 H) → pole R prawe', route='Para 9 cm, drut H. '
     'CAN baterii przychodzi tylko od pakietu i kończy się na U2 — lewych pól R/S nie ma (krótsza magistrala BMS).')
wire(pin('U2', 'CANL'), (31, 19), 'para', 'CANL_B', title='Y (BMS-L): N·V (U2 L) → pole S prawe', route='Ta sama para, drugi drut.',
     check='Omomierz: M·V ↔ pole R prawe = 0 Ω, N·V ↔ pole S prawe = 0 Ω, R ↔ S = przerwa; lewe pola R i S puste.', photo=True)
note('Test z CANable', 'Krokodylkami: CANable H → pole P lewe i pole R prawe, L → pole Q lewe i pole S prawe. 120 Ω między P i Q na płytce, zworka 120 Ω w CANable. USB do ESP. `ip link set can0 up type can bitrate 500000`, potem `tools/biurko_test.py ok`.',
     'Strona: can0 i can1 liczą ramki, zdarzenie `BUDZENIE OK`. Potem `biurko = 0`, restart: ramki nadal liczone, a candump pokazuje błędy ACK — dowód, że płytka nie nadaje. Zapisz wynik.')

# ======================================================================
st('E6', 'Wejścia S1, KL15, STAN', 'Filtry wejść. Nóżki masy R2, Z1 i C2 idą prosto na szynę masy w rzędzie N.', '')
mount('R2', 'R2 10k: F·N – F·Q', 'Leżąco wzdłuż kolumny F; nóżkę w F·N przylutuj razem z szyną masy.', 'Omomierz: F·Q ↔ A·N ≈ 10 kΩ.')
mount('Z1', 'Z1 Zener 3,3 V: G·N – G·Q', 'Pasek (katoda) w G·Q, anoda w G·N na szynie masy.', 'Tryb diody: G·N → G·Q przewodzi, odwrotnie nie.')
mount('C2', 'C2 100 nF: H·N – H·O', 'Nóżka w H·N razem z szyną masy.', 'Omomierz: H·O ↔ A·N ≠ 0 Ω.')
wire(pin('R2', '2'), pin('Z1', 'K'), 'most', 'KL15', title='Węzeł KL15: F·Q → G·Q')
wire(pin('Z1', 'K'), pin('C2', '2'), 'kynar', 'KL15', title='Węzeł KL15: G·Q → H·O')
mount('R1', 'R1 27k: B·P – E·P', 'Leżąco, poziomo w rzędzie P.', 'Omomierz: B·P ↔ E·P ≈ 27 kΩ.')
wire(pin('R1', '2'), pin('R2', '2'), 'noga', 'KL15', title='R1 do węzła: E·P → F·Q')
wire((1, 11), pin('R1', '1'), 'kynar', 'P7', title='Odczep pinu 7: A·K → B·P', check='Omomierz: pole K lewe ↔ F·Q (węzeł) ≈ 27 kΩ.')
wire(pin('C2', '2'), pin('ESP', 'G0'), 'kynar', 'KL15', title='KL15 do ESP: H·O → R·M (GPIO0)', photo=True)
mount('R3', 'R3 1k: B·R – E·R', 'Leżąco, poziomo w rzędzie R.', 'Omomierz: B·R ↔ E·R ≈ 1 kΩ.')
mount('R4', 'R4 10k: J·O – J·R', 'Leżąco wzdłuż kolumny J.', 'Omomierz: J·O ↔ J·R ≈ 10 kΩ.')
mount('C3', 'C3 100 nF: H·Q – H·R', 'Ceramiczny, nóżki w kolumnie H.', '')
wire((1, 3), pin('R3', '1'), 'kynar', 'S1', title='S1 z pulpitu: A·C → B·R', route='Wzdłuż lewej krawędzi, obok mostków.')
wire(pin('R3', '2'), pin('C3', '1'), 'kynar', 'S1_IN', title='Węzeł S1: E·R → H·Q')
wire(pin('C3', '1'), pin('R4', '2'), 'kynar', 'S1_IN', title='Węzeł S1: H·Q → J·R')
wire(pin('C3', '2'), pin('C2', '1'), 'kynar', 'GND', title='C3 do masy: H·R → H·N', check='Omomierz: H·R ↔ A·N = 0 Ω.')
wire(pin('R4', '1'), pin('ESP', '3V3'), 'kynar', '3V3', title='R4 do 3V3: J·O → L·M')
wire(pin('R4', '2'), pin('ESP', 'G6'), 'kynar', 'S1_IN', title='S1 do ESP: J·R → P·M (GPIO6)')
wire((1, 4), (12, 4), 'kynar', 'GND', title='Masa pulpitu: A·D → L·D (GND ESP)', route='Obok pinów SD, nie przez nie.', check='Omomierz: pole D ↔ A·N = 0 Ω.')
note('Test S1', 'USB. Zewrzyj na chwilę pole C z polem D (lewe).', 'Konsola albo strona: zdarzenie `S1 NASZ`, po rozwarciu `S1 NAGRYWARKA`.', photo=True)
mount('R8', 'R8 10k: V·S – V·V', 'Leżąco wzdłuż kolumny V.', '')
mount('C4', 'C4 100 nF: X·S – X·T', 'Ceramiczny w kolumnie X.', '')
wire(pin('R8', '1'), pin('R5', '2'), 'kynar', '3V3', title='R8 do 3V3: V·S → W·R')
wire(pin('R8', '2'), pin('C4', '1'), 'kynar', 'STAN', title='Węzeł STAN: V·V → X·S')
wire(pin('C4', '2'), BUS(24), 'kynar', 'GND', title='C4 do masy: X·T → X·N', check='Omomierz: X·T ↔ A·N = 0 Ω.')
wire(pin('C4', '1'), pin('ESP', 'G4'), 'kynar', 'STAN', title='STAN do ESP: X·S → N·M (GPIO4)', photo=True)

# ======================================================================
st('E7', 'Zasilanie 12 V', 'Dopiero gdy masz zasilacz 12 V (≥ 0,5 A) albo aku przez bezpiecznik 1 A. USB odłączone.', 'zasilacz 12 V, multimetr z pomiarem prądu')
mount('D1', 'D1 1N4007: A·U – E·U', 'Pasek (katoda) w E·U.', 'Tryb diody: A·U → E·U przewodzi.')
wire(('L', 21), pin('D1', 'A'), 'most', '12V_IN', title='Mostek: pole U → nóżka D1 w A·U', text='Od góry, z pola do pierścienia otworu A·U, w którym siedzi już nóżka D1.', side='top',
     check='Omomierz: pole U ↔ A·U = 0 Ω.')
mount('D2', 'D2 P6KE27A: A·W – F·W', 'Pasek (katoda) w F·W, anoda w A·W.', 'Tryb diody: A·W → F·W przewodzi.')
bridge('L', 'V', 'GND')
wire((1, 22), pin('D2', 'A'), 'most', 'GND', title='Masa: A·V → A·W (anoda D2)')
wire((1, 22), BUS(1), 'w05', 'GND', title='Masa zasilania: A·V → A·N (szyna)', route='Wzdłuż lewej krawędzi od spodu.', check='Omomierz: pole V ↔ szyna masy = 0 Ω.')
mount('C1', 'C1 100 µF/50 V: H·U (+) – I·U (−)', 'Stojąco; dłuższa nóżka (+) w H·U, pasek (−) w I·U.', '')
wire(pin('C1', '−'), BUS(9), 'w025', 'GND', title='C1 do masy: I·U → I·N', check='Omomierz: I·U ↔ A·N = 0 Ω.')
wire(pin('D1', 'K'), pin('C1', '+'), 'noga', '12V_F', title='12 V: E·U → H·U', text='Nóżkę katody D1 zegnij od spodu wzdłuż rzędu U do H·U.', via=[(6, 21), (7, 21)])
wire(pin('D2', 'K'), (6, 21), 'noga', '12V_F', title='12 V: F·W → F·U', text='Nóżkę katody D2 zegnij w górę kolumny F do drutu w rzędzie U.')
mount('F1', 'F1 MF-R025: F·X – H·X', 'Stojąco.', '')
wire(pin('F1', '1'), pin('D2', 'K'), 'most', '12V_F', title='F1 do 12 V: F·X → F·W')
mount('PS', 'Pololu pionowo: B·Z – E·Z', 'SHDN B·Z (wolny), VIN C·Z, GND D·Z, VOUT E·Z. Elementami do środka płytki. Kropla kleju u podstawy po testach.', '', photo=True)
wire(pin('PS', 'VIN'), pin('F1', '1'), 'w025', '12V_F', title='VIN: C·Z → F·X')
wire(pin('PS', 'GND'), pin('D2', 'A'), 'w025', 'GND', title='GND Pololu: D·Z → A·W')
note('Test zasilania 12 V', 'Najpierw omomierz: pole U ↔ pole V ≠ 0. Potem 12 V na pola U (+) i V (−), USB odłączone. Wyjście Pololu (E·Z) jeszcze NIE jest połączone z 5 V.',
     'E·Z = 5,0–5,1 V, prąd < 5 mA. Odwrócona biegunowość przez 5 s: prąd 0, nic się nie grzeje.')
wire(pin('PS', 'VOUT'), pin('ESP', '5V'), 'w025', '5V', title='5 V: E·Z → Y·M (5V ESP)', route='Pod U2 i U1, nad słupkiem J·Y.',
     text='Od teraz USB podłączaj tylko razem z 12 V.')
note('Test: ESP z 12 V', '12 V, USB odłączone.', 'ESP startuje, strona WWW działa. Zapisz prąd z Wi‑Fi: ____ mA.')
note('Test KL15', '12 V z zasilacza na chwilę na pole K (lewe) — to przelot pinu 7, po obu stronach jeszcze nic nie ma.',
     'F·Q (węzeł) = 3,0–3,3 V; strona `kl15: true`, zdarzenie `KL15 ZAL`; po odłączeniu `KL15 wyl`.', photo=True)

# ======================================================================
st('E8', 'Przekaźniki', 'K1 przerywa CAN auta, K2 wpina terminację i daje sygnał STAN. Q1 włącza cewki.', '')
mount('K1', 'K1: wlutuj przekaźnik', 'Rzędy O i R, kolumny Z…D′; pin 1 (znacznik) w Z·R, pin 10 w Z·O.', 'Omomierz: Z·R ↔ Z·O ≈ 1030 Ω; B′·O ↔ C′·O = 0 Ω (styk 8–7).')
mount('K2', 'K2: wlutuj przekaźnik', 'Rzędy T i W, kolumny Z…D′; pin 1 w Z·W, pin 10 w Z·T.', 'Omomierz: Z·W ↔ Z·T ≈ 1030 Ω.', photo=True)
mount('D3', 'D3 1N4148 od spodu na K1', 'Wprost na pinach cewki K1: anoda Z·O (pin 10), pasek Z·R (pin 1).', 'Tryb diody: Z·O → Z·R przewodzi.', side='bottom')
mount('D4', 'D4 1N4148 od spodu na K2', 'Anoda Z·T (pin 10), pasek Z·W (pin 1).', 'Tryb diody: Z·T → Z·W przewodzi.', side='bottom')
mount('Q1', 'Q1 BC337: C′·Y – E′·Y', 'C w C′·Y, B w D′·Y, E w E′·Y; płaska strona do krawędzi z dławikami.', '')
mount('R10', 'R10 1k: X·X – A′·X', 'Leżąco, poziomo.', '')
mount('R11', 'R11 10k: X·Z – A′·Z', 'Leżąco, poziomo.', '')
wire(pin('R10', '2'), pin('Q1', 'B'), 'kynar', 'Q1B', title='Baza Q1: A′·X → D′·Y')
wire(pin('R11', '2'), pin('Q1', 'B'), 'kynar', 'Q1B', title='Baza Q1: A′·Z → D′·Y')
wire(pin('ESP', 'G1'), pin('R10', '1'), 'kynar', 'REL', title='REL: S·M (GPIO1) → X·X')
wire(pin('C4', '2'), pin('K2', '2'), 'kynar', 'GND', title='Masa: X·T → A′·W (K2 pin 2)')
wire(pin('K2', '2'), pin('Q1', 'E'), 'kynar', 'GND', title='Masa: A′·W → E′·Y (emiter Q1)')
wire(pin('Q1', 'E'), pin('R11', '1'), 'kynar', 'GND', title='Masa: E′·Y → X·Z (R11)', check='Omomierz: E′·Y ↔ A·N = 0 Ω; X·Z ↔ A·N = 0 Ω.')
wire(pin('F1', '2'), pin('K2', '1'), 'kynar', '12V_LED', title='12 V cewek: H·X → Z·W', route='Nad słupkiem J·Y, wzdłuż rzędu W.')
wire(pin('K2', '1'), pin('K1', '1'), 'kynar', '12V_LED', title='12 V cewek: Z·W → Z·R')
wire(pin('Q1', 'C'), pin('K2', '10'), 'kynar', 'REL_C', title='Minus cewek: C′·Y → Z·T')
wire(pin('K2', '10'), pin('K1', '10'), 'kynar', 'REL_C', title='Minus cewek: Z·T → Z·O', check='Omomierz: C′·Y ↔ Z·O = 0 Ω; Z·R ↔ Z·O ≈ 1030 Ω.')
note('Test cewek', '12 V. Na chwilę zewrzyj drucikiem C′·Y (kolektor Q1) do masy.', 'Słychać klik obu przekaźników; prąd rośnie o ok. 23 mA. Po puszczeniu cisza.', photo=True)
note('Skręć parę', 'Skręcona para Kynar 6 cm, jeden drut oznaczony jako H.', '')
wire(pin('U1', 'CANH'), pin('K1', '8'), 'para', 'CANH_A', title='CAN-H auta do K1: R·V → B′·O')
wire(pin('U1', 'CANL'), pin('K1', '3'), 'para', 'CANL_A', title='CAN-L auta do K1: S·V → B′·R')
for row, net in (('O', 'GND'), ('P', 'CANH_P'), ('Q', 'CANL_P')):
    bridge('R', row, net)
wire((31, 15), BUS(31), 'most', 'GND', title='Ekran prawy do masy: E′·O → E′·N')
wire(pin('K1', '7'), (31, 16), 'kynar', 'CANH_P', title='K1 NC do pakietu: C′·O → E′·P', check='Omomierz: pole P lewe ↔ pole P prawe = 0 Ω (przez styk K1).')
wire(pin('K1', '4'), (31, 17), 'kynar', 'CANL_P', title='K1 NC do pakietu: C′·R → E′·Q', check='Omomierz: pole Q lewe ↔ pole Q prawe = 0 Ω; P prawe ↔ Q prawe = przerwa.')
wire(pin('K1', '8'), pin('K2', '8'), 'kynar', 'CANH_A', title='CAN-H do K2: B′·O → B′·T')
mount('R9', 'R9 120 Ω: A′·S – D′·S', 'Leżąco, poziomo między przekaźnikami.', '')
wire(pin('R9', '1'), pin('K2', '9'), 'most', 'TERM', title='Terminacja: A′·S → A′·T (K2 pin 9)')
wire(pin('R9', '2'), pin('K1', '3'), 'kynar', 'CANL_A', title='Terminacja do CAN-L: D′·S → B′·R')
wire(pin('K2', '3'), pin('C4', '1'), 'kynar', 'STAN', title='STAN z K2: B′·W → X·S', photo=True)
note('Test przekaźników', 'Najpierw w spoczynku, potem z cewkami (zwarcie C′·Y do masy).',
     'Spoczynek: P↔P i Q↔Q (lewe–prawe) = 0 Ω, P–Q lewe = przerwa, STAN wysoko. Zwarcie: klik, P↔P = przerwa, P–Q lewe = 120 Ω, strona: ALARM przekaźnik załączony bez polecenia. Po puszczeniu wszystko wraca.')

# ======================================================================
st('E9', 'Kontrolki pulpitu', 'Q2 (zielona), Q3 (czerwona) nad ESP i połączenia do pól pulpitu.', 'dioda LED z rezystorem 1k do testu')
mount('Q3', 'Q3 BC337: L·B – N·B', 'C w L·B, B w M·B, E w N·B; płaska strona w dół (do ESP).', '')
mount('Q2', 'Q2 BC337: R·B – T·B', 'E w R·B, B w S·B, C w T·B; płaska strona w górę (do krawędzi).', '')
mount('R12', 'R12 1k na stojąco: O·B / O·C', 'Korpus nad O·B, odgięta nóżka w O·C.', '')
mount('R13', 'R13 1k na stojąco: Q·B / Q·C', 'Korpus nad Q·B, odgięta nóżka w Q·C.', '', photo=True)
wire(pin('R12', '2'), pin('ESP', 'G23'), 'most', 'CZ_B', title='R12 do GPIO23: O·C → P·D')
wire(pin('R12', '1'), pin('Q3', 'B'), 'kynar', 'CZ_Q', title='R12 do bazy Q3: O·B → M·B')
wire(pin('R13', '2'), pin('ESP', 'G22'), 'most', 'ZIEL_B', title='R13 do GPIO22: Q·C → Q·D')
wire(pin('R13', '1'), pin('Q2', 'B'), 'kynar', 'ZIEL_Q', title='R13 do bazy Q2: Q·B → S·B')
wire(pin('Q3', 'E'), (12, 4), 'kynar', 'GND', title='Emiter Q3: N·B → L·D (GND)')
wire(pin('Q2', 'E'), (23, 4), 'kynar', 'GND', title='Emiter Q2: R·B → W·D (GND)', route='Obok słupka V·B, nie pod nim.')
wire(pin('Q3', 'C'), (1, 6), 'kynar', 'CZERW', title='Czerwona: L·B → A·F (pole F)', route='Za słupkiem J·B, przez rzędy D–H.')
wire(pin('Q2', 'C'), (1, 5), 'kynar', 'ZIEL', title='Zielona: T·B → A·E (pole E)')
wire(pin('F1', '2'), (1, 2), 'kynar', '12V_LED', title='+ kontrolek: H·X → A·B (pole B)', route='Wzdłuż lewej krawędzi.')
wire(pin('K1', '10'), (1, 7), 'kynar', 'REL_C', title='Żółta: Z·O → A·G (pole G)', photo=True)
note('Test kontrolek', '12 V. Dioda LED z rezystorem 1k: anoda do pola B, katoda kolejno do pól E, F i G.',
     'E: zielona błyska co 3 s; F: czerwona zgaszona (bez karty 2 błyski); G: świeci tylko przy zwarciu C′·Y do masy.')

# ======================================================================
st('E10', 'Odbiór płytki', 'Ostatnie pomiary przed kablami.', '')
note('Omomierz: zasilania', 'Bez zasilania.', '12 V (F·W) ↔ masa, 5 V (Y·M) ↔ masa, 3V3 (L·M) ↔ masa: żadne nie jest 0 Ω.')
note('Omomierz: przeloty', 'Pola I, J, K, L, M, P, Q lewe ↔ prawe; R, S prawe ↔ U2 (M·V, N·V).', 'Każda para 0 Ω; sąsiednie pola między sobą przerwa; żadne pole poza O, D i V nie dzwoni z masą.')
note('Prąd czuwania', '12 V przez amperomierz.', 'Z Wi‑Fi: ____ mA; bez Wi‑Fi (puste wifi_ssid): ____ mA.')
photo('Zdjęcia płytki', 'Obie strony, z góry, ostro. Trafią do dok/ w repo.')

# ======================================================================
st('E11', 'Kable do pól', 'Pigtaile Yazaki są już zaciśnięte i sprawdzone (MONTAZ, część E2). Każdy kabel: dławik, odciążenie, jedna żyła na krok.',
   'pigtail WIĄZKA, pigtail PAKIET, kabel zasilania z bezpiecznikiem, kabel pulpitu LiYY 6×0,25')
note('Kable przez dławiki', 'Nakrętki najpierw. WIĄZKA i zasilanie od lewej strony puszki, PAKIET od prawej, pulpit środkiem. Zostaw po ok. 12 cm w środku.', 'Każdy kabel w swoim dławiku, dławiki jeszcze luźne.')
note('Odciążenie', 'Każdy kabel przywiąż do płytki opaską albo nitką przez wolne otwory przy polach, zanim przylutujesz żyły.', 'Pociągnięcie za kabel nie przenosi siły na pola.')
ITEMS = [('I', 'pin 1'), ('J', 'pin 5'), ('K', 'pin 7'), ('L', 'pin 8'), ('M', 'pin 10'), ('O', 'ekran'), ('P', 'pin 6 (CAN-H)'), ('Q', 'pin 12 (CAN-L)'), ('R', 'X'), ('S', 'Y')]
for side, label in (('L', 'WIĄZKA'), ('R', 'PAKIET')):
    for row, what in ITEMS:
        if side == 'L' and row in ('R', 'S'): continue   # X/Y wiązki niepodłączone (zaślepki w pigtailu WIĄZKA)
        r = ri(row); kraw = 'lewe' if side == 'L' else 'prawe'
        chk = f'Omomierz: ekran ↔ szyna masy = 0 Ω.' if row == 'O' else f"Omomierz: styk {what} we wtyczce {label} ↔ pole {row} {kraw} = 0 Ω; ↔ sąsiednie pola = przerwa."
        add('cable', f'{label}: {what} → pole {row}', f"Żyła „{what}” pigtailu {label} na pole {row} ({'lewa' if side == 'L' else 'prawa'} krawędź), od góry.", chk, 'top',
            wire={'a': [side, r], 'b': [side, r], 't': 'cable', 'net': ''}, photo=(row in ('M', 'Q' if side == 'L' else 'S')))
for row, what, tip in (('U', '+12 V', 'czerwony, przez bezpiecznik 1 A przy klemie'), ('V', 'masa', 'czarny, oczko na śrubę masy')):
    add('cable', f'Zasilanie: {what} → pole {row}', f'Kabel zasilania: {what} ({tip}) na pole {row} lewe.', f'Omomierz: końcówka ↔ pole {row} = 0 Ω.', 'top',
        wire={'a': ['L', ri(row)], 'b': ['L', ri(row)], 't': 'cable', 'net': ''})
for row, what in (('B', '+ wszystkich kontrolek'), ('C', 'przełącznik S1'), ('D', 'masa (drugi biegun S1)'), ('E', 'katoda zielonej'), ('F', 'katoda czerwonej'), ('G', 'katoda żółtej')):
    add('cable', f'Pulpit: {what} → pole {row}', f'Żyła kabla pulpitu ({what}) na pole {row} lewe. Zapisz kolor żyły.', f'Omomierz: żyła w pulpicie ↔ pole {row} = 0 Ω.', 'top',
        wire={'a': ['L', ri(row)], 'b': ['L', ri(row)], 't': 'cable', 'net': ''}, photo=(row == 'G'))
note('Test 1:1 przez puszkę', 'Wtyczka WIĄZKA ↔ wtyczka PAKIET, styk po styku (piny 1, 5, 6, 7, 8, 10, 12). X i Y tylko we wtyczce PAKIET: X ↔ M·V, Y ↔ N·V (U2).', 'Każdy pin z samym sobą 0 Ω (6 i 12 przez styki K1), z sąsiadami przerwa. Wynik ___/7; X/Y do U2 ___/2. We wtyczce WIĄZKA gniazda X/Y z zaślepkami, bez styków.')
note('Płytka w obudowie', 'Przykręć płytkę 4 wkrętami, dokręć dławiki, kable spięte opaskami, nic nie wisi na lutach.', 'Zdjęcie wnętrza.', photo=True)
note('Test całości na stole', '12 V na końcówki zasilania, CANable na styki 6/12 wtyczki WIĄZKA (jak w teście CAN).', 'Ramki liczone, przekaźniki klikają przy zwarciu, przelot 1:1 nadal 0 Ω. Lakier dopiero po pierwszych jazdach (MONTAZ, część F).')

for i, s in enumerate(steps, 1): s['n'] = i
from etykiety import tr   # litery rzędów wg nadruku usera (rzędy odwrócone)
for s in steps:
    for k in ('title', 'text', 'check'): s[k] = tr(s[k])
for s in STAGES:
    for k in ('title', 'intro', 'need'): s[k] = tr(s[k])
json.dump({'stages': STAGES, 'steps': steps}, open(sys.argv[1] if len(sys.argv) > 1 else 'kroki.json', 'w'), ensure_ascii=False)
print(len(steps), 'kroków;', sum(1 for s in steps if s['photo']), 'ze zdjęciem')
for s in STAGES: print(' ', s['key'], s['title'], sum(1 for x in steps if x['stage'] == s['key']))
