# Rozmieszczenie części na płytce 90x70 mm (widok z góry, x w prawo, y w dół, mm od lewego górnego rogu).
# Pozycja = pad 1 footprintu, obrót w stopniach (KiCad: dodatni = przeciwnie do wskazówek zegara).
#
# Pasy:  x 0-10   wszystkie kable (kolumna zewn. x=3,3: auto/wiązka/zasilanie/pulpit, wewn. x=8,1: pakiet),
#        x 11-26  zasilanie (góra), filtry wejść, przekaźniki K1/K2 (dół),
#        x 26-34  D3/D4/R9/R8 przy przekaźnikach,  x 34-90 ESP (góra, antena przy prawej krawędzi),
#        moduły CAN (dół, środek), karta SD (prawy dół, gniazdo przy krawędzi).
W, H = 90.0, 70.0
OTWORY = [(29.76, 5.79), (60.24, 5.79), (29.76, 64.21), (60.24, 64.21)]   # słupki KM-178G (jak w prototypie)
ANTENA = (85.8, 10.0, 90.0, 36.0)       # antena poza pinami: bez miedzi na obu warstwach
# antena nad pinami 1/17 (x 82,5-85,8): tylko ścieżki do tych pinów, bez wylewki masy
ANTENA_PINY = (82.4, 10.0, 85.8, 36.0)

KOL_ZEWN, KOL_WEWN = 3.3, 8.1
RZAD = [4.0 + 5.0 * i for i in range(13)]
KABLE = {   # ref: (x, y)
    'J1': (KOL_ZEWN, RZAD[0]), 'J2': (KOL_WEWN, RZAD[0]),
    'J3': (KOL_ZEWN, RZAD[1]), 'J4': (KOL_WEWN, RZAD[1]),
    'J5': (KOL_ZEWN, RZAD[2]), 'J6': (KOL_WEWN, RZAD[2]),
    'J7': (KOL_ZEWN, RZAD[3]), 'J8': (KOL_WEWN, RZAD[3]),
    'J9': (KOL_ZEWN, RZAD[4]), 'J10': (KOL_WEWN, RZAD[4]),
    'J11': (KOL_ZEWN, RZAD[5]), 'J12': (KOL_WEWN, RZAD[5]),
    'J13': (KOL_ZEWN, RZAD[6]), 'J14': (KOL_WEWN, RZAD[6]),
    'J15': (KOL_ZEWN, RZAD[7]), 'J16': (KOL_WEWN, RZAD[7]),
    'J17': (KOL_ZEWN, RZAD[8]), 'J18': (KOL_WEWN, RZAD[8]),
    'J19': (KOL_ZEWN, RZAD[9]), 'J20': (KOL_WEWN, RZAD[9]),
    'J21': (KOL_ZEWN, RZAD[10]), 'J22': (KOL_WEWN, RZAD[10]),
    'J23': (KOL_ZEWN, RZAD[11]), 'J24': (KOL_WEWN, RZAD[11]),
    'J25': (KOL_ZEWN, RZAD[12]), 'J26': (KOL_WEWN, RZAD[12]),
}
# Otwory na nitkę/opaskę między rzędami kabli (odciążenie), środek między kolumnami.
NITKA = [((KOL_ZEWN + KOL_WEWN) / 2, y + 2.5) for y in RZAD[:-1]]

A, B = 11.5, 22.0     # dwie kolumny drobnych części po lewej
CZESCI = {   # ref: (x, y, obrót)
    'ESP': (84.6, 11.6, 180),
    'SD': (69.9, 59.2, 180),
    'U1': (61.0, 37.7, -90), 'U2': (61.0, 49.0, -90),
    'K1': (13.0, 42.0, 0), 'K2': (13.0, 53.8, 0),
    # zasilanie
    'D1': (23.0, 2.4, 180), 'D2': (11.8, 7.0, 0), 'C1': (14.75, 13.6, 0), 'F1': (23.5, 11.0, -90),
    'PS': (35.4, 2.8, 0),
    # filtry wejść S1 / KL15 i sterowanie przekaźnikami
    'R3': (A, 22.0, 0),
    'R4': (A, 25.3, 0),
    # C2/C3 na dole: korytarz x 19-34, y 17-27 wolny pod wtyczkę USB-C wchodzącą do ESP
    'C3': (42.6, 64.6, 0), 'C2': (49.8, 64.6, 0),
    'R2': (A, 28.6, 0), 'Z1': (B, 28.6, 0),
    'R10': (B, 31.6, 0),
    'R1': (A, RZAD[6], 0),            # w linii rzędu P7: odczep KL15 krótką ścieżką z J14
    'R11': (A, 37.3, 0), 'Q1': (26.5, 37.6, 0),
    # przy przekaźnikach
    'D3': (27.3, 49.12, 90), 'R9': (30.8, 41.5, -90),
    'D4': (27.3, 59.6, 90), 'R8': (30.8, 51.6, -90), 'C4': (35.0, 64.6, 0),
    # podciągnięcia CAN, odsprzęganie modułów
    'R5': (46.0, 2.0, 0), 'R6': (46.0, 6.5, 0),
    'C6': (66.8, 38.4, -90), 'C5': (66.8, 55.0, 90), 'R7': (65.8, 64.5, 0),
    # kontrolki pulpitu
    'R13': (64.5, 2.0, 0), 'R12': (74.6, 2.0, 0), 'Q2': (66.0, 7.0, 0), 'Q3': (76.0, 7.0, 0),
}
CZESCI.update({r: (x, y, 0) for r, (x, y) in KABLE.items()})
