# Montaż rejestratora — plan i lista kroków

Robimy punkt po punkcie. Każdy etap kończy się testem, żeby ewentualny błąd był
zawsze w ostatnim kroku, nie „gdzieś w puszce”. Pola `[ ]` odhaczaj, w pola `____`
wpisuj pomiary — potem ten plik idzie do repo jako dokumentacja egzemplarza.

Oznaczenia: **U1** transceiver CAN AUTO (strona auta), **U2** transceiver CAN BMS
(strona ZE50), **K1** przekaźnik przerywający CAN auta, **K2** przekaźnik terminacji +
styk stanu, **Q1** tranzystor cewek, **Q2/Q3** tranzystory kontrolek, **J1…J6** punkty
wejścia kabli na płytkę. Kolory żył: CAN-H **zielony**, CAN-L **szary** (jak w wiązce
Renault), +12 V czerwony, masa czarny, 5 V pomarańczowy, 3,3 V żółty.

---

## Część A — inwentaryzacja i pomiary (nic jeszcze nie lutujemy)

Bez tych danych rozmieszczenie jest szkicem. Z nimi staje się planem.

### A1. Moduły
- [ ] ESP32-C6 Waveshare: długość ____ mm, szerokość ____ mm, rozstaw rzędów pinów ____ mm,
      liczba pinów w rzędzie ____. Które pola nadruku to `VCC_5V`, `3V3`, `GND`?
- [ ] KAmod CAN (SN65HVD230) ×2: wymiary ____ × ____ mm. Nadruk pinów: ____________________.
      **Czy jest pin `Rs` / `S`?** [ ] tak [ ] nie. **Czy na płytce jest rezystor 120 Ω między
      CANH a CANL?** zmierz omomierzem bez zasilania: CANH–CANL = ____ Ω
      (120 Ω = jest, do usunięcia; >1 MΩ = brak). Zdjęcia obu stron do `dok/`.
- [ ] KAmod microSD: wymiary ____ × ____ mm, nadruk VCC: [ ] 3,3 V [ ] 5 V [ ] 3,3–5 V.
      Jeśli moduł ma konwerter poziomów zasilany 5 V, MISO może dawać 5 V — ESP32-C6
      **nie toleruje 5 V na GPIO**. Zasilamy z 3,3 V, jeśli nadruk na to pozwala.
- [ ] Przetwornica: która przyszła? [ ] D36V28F5 [ ] D24V5F5 [ ] inna: ________.
      Piny wg nadruku: VIN, GND, VOUT (EN i PG zostają wolne).
- [ ] Przekaźniki TQ2-12V ×2: **rozpoznanie pinów omomierzem** (nie ufamy pamięci):
      cewka = para pinów ~1,03 kΩ; każdy biegun = trójka pinów, w spoczynku COM–NC = 0 Ω,
      COM–NO = ∞. Podaj 12 V na cewkę (ogranicz prąd 50 mA): NC otwiera, NO zamyka.
      Zapisz na kartce szkic z numerami: cewka ____/____, biegun A: COM ____ NC ____ NO ____,
      biegun B: COM ____ NC ____ NO ____.

### A2. Obudowa i kable
- [ ] **Obudowa: Maszczyk KM-178G** (TME, ABS, IP65, zewn. 90×135×35 mm). Z57JH odpadła —
      55 mm wysokości. Z rysunku producenta (sprawdź suwmiarką po dostawie):
      wnętrze 79,7 × 122,6 mm, głębokość korpusu ~24,5 mm + pokrywa ~6 mm; ścianki 2,1 mm;
      śruby pokrywy tylko w 2 przeciwległych narożnikach; w dnie 8 słupków **wys. 6 mm,
      otwór Ø2,5** — rozstaw 58,3 mm w poprzek, wzdłuż pary co **30 mm** (wewnętrzne) i 96 mm
      (zewnętrzne). Zmierzone: wnętrze ____ × ____, głębokość korpusu ____ mm.
- [ ] Płytka **70×90 na 4 WEWNĘTRZNYCH słupkach** (30 × 58,3 mm), dłuższym bokiem wzdłuż
      obudowy. Zostają **dwie kieszenie ~16 × 80 mm na końcach** — tam przeloty żyła–żyła —
      i ~5 mm między płytką a długimi ściankami. Nad płytką ~23 mm (najwyższe elementy ~12 mm).
      Płytki 100×70 nie robimy: nie zostawia miejsca na przeloty.
- [ ] Dławiki: 2× PG11 (HELU) i **4× PG7** (zasilanie, pulpit
      i po jednym na parę przewodów 0,5 mm² przy każdym HELU — jeden dławik uszczelnia tylko
      jeden kabel okrągły). Dławiki mają patrzeć **w dół** po montażu w aucie. Szkic na kartce.
      Wszystkie 6 na jednej długiej ściance: nakrętki ~22+22+4×15 ≈ 104 mm z 122 — ciasno, ale
      wchodzi. Oba PG11 nad kieszeniami (końce), PG7 w środku. **Wysokość:** nakrętka PG11
      ~22 mm przy ściance 24,5 mm ⇒ otwór dokładnie w połowie (~14 mm od spodu zewn.), luz ~1 mm.
      Gdy HELU ≤ 8 mm ⇒ **PG9 zamiast PG11** (nakrętka ~19 mm, wygodnie).
- [ ] HELU 6×2: Ø kabla ____ mm (≤ 8 mm ⇒ PG9; większy ⇒ PG11-10J, zakres sprawdź na karcie), Ø żyły w izolacji
      ____ mm (uszczelka 0,3 mm²: ok. 0,8–1,4 mm).

**Styki i uszczelki Yazaki RH — idą w stałych parach z przekrojem przewodu** (katalog Yazaki):

| przewód | styk M / Ż | uszczelka | gdzie |
|---|---|---|---|
| HELU 0,34 mm² | 7114-**4415**-02 / 7116-**4415**-02 | 7158-**3165-90** niebieska (lub 3166-60 zielona) | wszystkie piny poza 1 i 7 |
| FLRY-B **0,5 mm²** | 7114-**4416**-02 / 7116-**4416**-02 | 7158-**3167-80** brązowa | **pin 1 (KL30) i pin 7 (KL15)** |
| FLRY-B 0,75 mm² | 7114-**4417**-02 / 7116-**4417**-02 | 7158-**3168-80** | **zapas** — pin 7 tylko gdy pomiar F7a > ~3 A |

Oryginalna wiązka ma na pinie 1 przewód 0,5 mm², na pinie 7 — 0,75 mm² (openinverter, do
potwierdzenia suwmiarką). Dlatego piny 1 i 7 idą osobnymi przewodami 0,5 mm² obok HELU.

- [ ] Mam: styki 4415 M ____ / Ż ____, styki 4416 M ____ / Ż ____ (potrzeba po 8 / 8 + zapas),
      uszczelki niebieskie ____ (potrzeba 40 + zapas), **brązowe 7158-3167-80 ____ (potrzeba 8 + zapas)**.
      Brązowe: Mouser `7158316780` (UE, bez cła), LCSC `C715670`, auto-click.co.uk (UK, cło). TME ich nie ma.
- [ ] FLRY-B 0,5 mm²: czerwony (pin 1) i fioletowy (pin 7), po ~3 m (2 pigtaile + przedłużka).
- [ ] **Zapas na wariant 0,75 mm² dla pinu 7** (tanie, oszczędza drugie zamówienie): FLRY-B 0,75 ~2 m (TME),
      styki 7114-4417-02 i 7116-4417-02 po 4–5 szt., uszczelki 7158-3168-80 5–6 szt. (Mouser/LCSC).
      **Montujemy najpierw 0,5 mm²**; 0,75 tylko jeśli pomiar F7a wyjdzie wysoki.
      Dlaczego oryginał ma 0,75: pin 7 to +12 V za przekaźnikiem głównym (bezp. 25 A), najpewniej
      zasila cewki styczników w pakiecie (piny 8/10 sterują nimi od strony masy) — chwilowo kilka A.
      Przewód 0,5 mm² na ~1,6 m to przenosi (spadek ~0,1–0,2 V przy 3 A); granicą jest styk RH 0,64
      (~6 A na pin), nie przekrój.
- [ ] Przydział par HELU → piny złącza (ten sam w obu pigtailach i przedłużce!):

| para HELU (kolory) | pin A | pin B | uwaga |
|---|---|---|---|
| 1: ________ / ________ | 6 CAN-H auto | 12 CAN-L auto | **nie przelot** — na płytkę przez K1 |
| 2: ________ / ________ | X CAN-H BMS = pin ____ | Y CAN-L BMS = pin ____ | **tylko od pakietu** (przedłużka + pigtail B) → U2; w pigtailu A zaślepki (19.11) |
| 3: ________ / ________ | 3 masa | 4 masa | przelot |
| 4: ________ / ________ | 5 masa | wolny pin ____ (2/9/11 poza X/Y) | przelot |
| 5: ________ / ________ | 8 stycznik | 10 precharge | przelot, **nie dotykać** |
| 6: ________ / ________ | wolny pin ____ | zapas | przelot / niepodłączona |
| FLRY-B 0,5 czerwony | **1 KL30** | — | przelot |
| FLRY-B 0,5 fioletowy | **7 KL15** | — | przelot + odczep KL15 na J5 |

### A3. Pomiary w aucie (wtyczka LV odpięta od pakietu, zapłon wyłączony)
- [ ] Ciągłość pary spod maski ↔ piny wtyczki wiązki: X = pin ____, Y = pin ____.
- [ ] Które z pinów 3/4/5 mają masę do karoserii: ____ (gdyby X/Y były wśród nich, tabela A2
      wymaga przestawienia).
- [ ] Od strony pakietu (uśpiony): opór X–Y = ____ Ω (ok. 60 = dwa terminatory; ok. 120 =
      jeden, wtedy pytanie o dołożenie 120 Ω rozstrzygamy przed trybem tłumacza).
- [ ] Od strony pakietu: opór 6–12 = ____ Ω (spodziewane ~120: terminator starego tłumacza).
- [ ] Od strony wiązki: opór 6–12 = ____ Ω (spodziewane ~120: terminator w aucie).
- [ ] vLinker z pary spod maski **odpięty**.

---

## Część B — rozmieszczenie na płytce 70×90

> ⚠️ **18.11.2026 — ZASTĄPIONE przez `dok/plytka.html` (wersja 2).** Kable lutowane do pól krawędziowych (bez J1–J6): lewa krawędź = wiązka + zasilanie + pulpit, prawa = pakiet; przeloty 1/5/7/8/10 przez płytkę (spód: przy krawędziach rzędy I–M, pod ESP G–K — 19.11, bo dolne piny ESP są w rzędzie M); ESP w rzędach D–M; U1/U2 pionowo; otwory słupków J·B, V·B, J·Y, V·Y. Układ generuje `dok/plytka_layout.py` (sprawdza kolizje). Poniżej stara wersja — tylko do wglądu.

Płytka leży 90 mm w poziomie, 70 mm w pionie. **Dolna krawędź = wszystkie kable z
zewnątrz** (po montażu w aucie to krawędź przy dławikach, czyli dół puszki). Góra =
antena ESP, najdalej od kabli i blachy.

```
     0        10        20        30        40        50        60        70        80        90 mm
 70 ┌──────────────────────────────────────────────────────────────────────────────────────────┐
    │  USB-C ◄ [ ESP32-C6  ═══════════════════ antena ► ]        ·        [ KAmod microSD ]     │
 60 │          (USB ku lewej krawędzi: dostęp przy zdjętej pokrywie)       4 linie SPI ≤ 6 cm  │
    │                                                                                          │
 50 │   Q1  Q2  Q3        KL15: R27k R10k Z3V3 C100n       U1 CAN AUTO         U2 CAN BMS      │
    │  (BC337 ×3)         S1:  R1k R10k C100n              [ KAmod CAN ]       [ KAmod CAN ]   │
 40 │   R1k R10k ×3       STAN: R10k C100n                 pull-up 10k TX ×2, R1k do Rs        │
    │                                                                                          │
 30 │   D1 1N4007  TVS  C100µ   [ POLOLU 5V ]     MF-R025      [ K1 ]   [ K2 ]  R120           │
    │   (zasilanie, lewa strona, daleko od CAN)                 D1N4148 ×2                      │
 20 │                                                                                          │
    │  J1          J6 pulpit 6p (3,81)       J5         J2 CAN-A    J3 CAN-P    J4 BMS          │
 10 │  +12 GND     +12 GND S1 Z C Ż          KL15 GND   H  L        H  L        X  Y            │
    │  ◄── szyna GND wzdłuż dolnej krawędzi (gruby ocynowany drut) ──────────────────────────► │
  0 └──────────────────────────────────────────────────────────────────────────────────────────┘
       otwory Ø3 NIE w rogach — na słupkach KM-178G (patrz niżej)
```

**Otwory mocujące (KM-178G, wewnętrzne słupki 30 × 58,3 mm, płytka wycentrowana):**
(30; 5,85), (60; 5,85), (30; 64,15), (60; 64,15) mm wg osi rysunku. To nie jest siatka
2,54 — wiercić Ø3 w zmierzonych miejscach. ⚠️ Górne dwa wypadają pod ESP32, dolne przy
J6/J2 — **rozmieszczenie poprawiane po części A** (ESP przesunąć albo zostawić łeb wkręta
pod modułem, jeśli zmieści się pod goldpinami).

Zasady:
- **CAN po prawej, zasilanie po lewej**, ESP między nimi, SD przy ESP.
- Odczepy CAN (J2 → U1, J4 → U2) to **skręcone pary ≤ 5 cm**; K1 i K2 tuż przy J2/J3.
- Rezystory i kondensatory każdego wejścia siedzą **przy GPIO**, nie przy złączu.
- Szyna masy: gruby drut wzdłuż dolnej krawędzi; druga, cieńsza, 3,3 V wzdłuż środka.
- Elektrolit 100 µF/50 V położony na boku (wysokość!), zabezpieczony klejem po testach.
- Płytka na 4 wewnętrznych słupkach obudowy (wys. 6 mm); przeloty żyła–żyła (część E) leżą
  w **kieszeniach na końcach** obudowy (~16 mm), nie pod płytką ani nad nią.

---

## Część C — lista połączeń (netlista)

> ⚠️ **18.11.2026:** oznaczenia J1–J6 nieaktualne — pola krawędziowe i sieci w `dok/plytka.html` (tabele pól + lista elementów). Logika obwodów bez zmian, poza: R7 1 kΩ do Rs obu KAmod (Rs ma na module 10k do masy — cięcia ścieżek nie trzeba), 120 Ω na KAmod to zworka (zdjąć), cewka TQ2 spolaryzowana: + pin 1, − pin 10; COM 3/8, NC 4/7, NO 2/9.

Każda linia to jeden przewód lub ścieżka. Odhaczaj po zlutowaniu **i** po sprawdzeniu
omomierzem (ciągłość + brak zwarcia do sąsiada).

### C1. Zasilanie
| | sieć | od | do | uwagi |
|---|---|---|---|---|
| [ ] | 12V_IN | J1 (+) | D1 1N4007 anoda | z aku przez bezpiecznik 1 A przy klemie |
| [ ] | 12V_F | D1 katoda | TVS P6KE27A katoda; C1 100 µF (+); Pololu VIN; MF-R025 wej. | pasek TVS = katoda |
| [ ] | GND | J1 (−) | szyna GND | masa karoserii przy aku; TVS anoda, C1 (−), Pololu GND |
| [ ] | 5V | Pololu VOUT | ESP `VCC_5V` | + 220 µF/16 V przy ESP (opcja) |
| [ ] | 3V3 | ESP `3V3` | szyna 3,3 V → U1 VCC, U2 VCC, SD VCC (jeśli 3,3 V), pull-upy | **nic z 5 V na GPIO** |
| [ ] | 12V_LED | MF-R025 wyj. | K1 cewka (+), K2 cewka (+), J6.1 | gałąź cewek i kontrolek, 0,25 A |

### C2. Przekaźniki i kontrolki
| | sieć | od | do | uwagi |
|---|---|---|---|---|
| [ ] | REL_C | K1 cewka (−), K2 cewka (−) | Q1 kolektor; J6.6 (żółta, katoda) | |
| [ ] | — | D3 1N4148: anoda REL_C, katoda 12V_LED | przy K1 | dioda gasząca |
| [ ] | — | D4 1N4148: anoda REL_C, katoda 12V_LED | przy K2 | |
| [ ] | REL | ESP GPIO1 | R 1k → Q1 baza | |
| [ ] | — | Q1 baza | R 10k → GND | baza nie pływa przy starcie |
| [ ] | — | Q1 emiter | GND | |
| [ ] | ZIEL | ESP GPIO22 | R 1k → Q2 baza; Q2 emiter GND; Q2 kolektor → J6.4 | |
| [ ] | CZERW | ESP GPIO23 | R 1k → Q3 baza; Q3 emiter GND; Q3 kolektor → J6.5 | |

### C3. CAN AUTO (strona auta, piny 6/12) z przerwaniem K1 i terminacją K2
| | sieć | od | do | uwagi |
|---|---|---|---|---|
| [ ] | CANH_A | J2.H (pin 6 z wiązki) | U1 CANH; K1 biegun A **COM**; K2 biegun A **COM** | skręcona para z CANL_A |
| [ ] | CANL_A | J2.L (pin 12 z wiązki) | U1 CANL; K1 biegun B **COM**; R120 koniec 2 | |
| [ ] | CANH_P | K1 biegun A **NC** | J3.H (pin 6 do pakietu) | NC = przelot bez prądu |
| [ ] | CANL_P | K1 biegun B **NC** | J3.L (pin 12 do pakietu) | |
| [ ] | — | K2 biegun A **NO** | R 120 Ω koniec 1 | terminacja tylko w trybie NASZ |
| [ ] | STAN | K2 biegun B **COM** | ESP GPIO4; R 10k → 3V3; C 100 nF → GND | |
| [ ] | — | K2 biegun B **NO** | GND | styki załączone = GPIO4 nisko |
| [ ] | — | K1 biegun A/B **NO** | wolne | |

### C4. CAN BMS (strona ZE50, piny X/Y) — tylko odczep
| | sieć | od | do | uwagi |
|---|---|---|---|---|
| [ ] | CANH_B | J4.X | U2 CANH | skręcona para |
| [ ] | CANL_B | J4.Y | U2 CANL | polaryzację potwierdzi dopiero odbiór ramek w aucie; jeśli `can1` = 0 ramek przy żywej baterii, zamienić X↔Y na J4 |

### C5. Transceivery ↔ ESP
| | sieć | od | do | uwagi |
|---|---|---|---|---|
| [ ] | AUTO_TX | ESP GPIO2 | U1 D (TXD); **R 10k → 3V3** | pull-up = recesyw przy starcie |
| [ ] | AUTO_RX | U1 R (RXD) | ESP GPIO3 | |
| [ ] | BMS_TX | ESP GPIO10 | U2 D (TXD); **R 10k → 3V3** | |
| [ ] | BMS_RX | U2 R (RXD) | ESP GPIO11 | |
| [ ] | STBY | ESP GPIO5 | **R 1k** → U1 Rs i U2 Rs | wysoko = listen-only sprzętowo. Jeśli KAmod nie ma pinu Rs: przeciąć ścieżkę Rs–GND na module i wyprowadzić drutem; jeśli się nie da — zostawić i ustawić `STBY = -1` w menuconfig |
| [ ] | — | 100 nF między VCC a GND | przy każdym KAmod | |
| [ ] | — | **120 Ω na modułach usunięte** | U1 i U2 | zmierz CANH–CANL po usunięciu: >1 MΩ |

### C6. Karta SD
| | sieć | od | do |
|---|---|---|---|
| [ ] | SD_CS | ESP GPIO18 | SD CS |
| [ ] | SD_SCK | ESP GPIO19 | SD SCK |
| [ ] | SD_MOSI | ESP GPIO20 | SD MOSI (DI) |
| [ ] | SD_MISO | SD MISO (DO) | ESP GPIO21 |
| [ ] | — | SD VCC → 3V3 (lub 5V wg A1), SD GND → GND | 100 nF przy module |

### C7. Wejścia KL15 i S1
| | sieć | od | do | uwagi |
|---|---|---|---|---|
| [ ] | KL15_IN | J5.KL15 (odczep pinu 7) | R 27k → węzeł | |
| [ ] | — | węzeł | R 10k → GND; Zener 3,3 V (katoda węzeł, anoda GND); C 100 nF → GND; ESP GPIO0 | 12 V → 3,2 V |
| [ ] | — | J5.GND | szyna GND | masa odniesienia odczepu |
| [ ] | S1_IN | J6.3 | R 1k → węzeł | |
| [ ] | — | węzeł | R 10k → 3V3; C 100 nF → GND; ESP GPIO6 | zwarte do masy = NASZ |

### C8. Złącze pulpitu J6 (3,81 mm, 6 pól) i kabel LiYY 6×0,25
| pole | sieć | kolor LiYY | w pulpicie |
|---|---|---|---|
| 1 | 12V_LED | ________ | anody wszystkich 3 kontrolek (12 V, z własnym rezystorem) |
| 2 | GND | ________ | jeden biegun S1 |
| 3 | S1_IN | ________ | drugi biegun S1 |
| 4 | ZIEL | ________ | katoda zielonej |
| 5 | CZERW | ________ | katoda czerwonej |
| 6 | REL_C | ________ | katoda żółtej (świeci, gdy cewki pod prądem — sprzętowo) |

### C9. Ekran HELU
- [ ] Ekrany obu HELU → szyna GND **tylko w puszce**, po stronie złączy Yazaki odcięte i zaizolowane.

Bilans elementów: 10k ×6, 1k ×5 (wszystkie z koszyka — bez zapasu), 27k ×1, 120 Ω ×1,
100 nF ×5, 1N4148 ×2, BC337 ×3, Zener ×1, TVS ×1, 1N4007 ×1, MF-R025 ×1.

---

## Część D — kolejność montażu płytki (każdy etap z testem)

> ⚠️ **18.11.2026 — ZASTĄPIONE przez kroki montażu:** https://claude.ai/artifact/NK1wRqVpWw9X6nvo2ksNRc (kopia: `dok/montaz.html`, źródła: `dok/src/`). 220 małych kroków z otworami i pomiarem, zdjęcia w punktach kontrolnych, postęp zapisany na koncie (wraca się do ostatniego kroku). Poniżej stara wersja — tylko do wglądu.

**Tryb pracy (ustalony 18.11.2026):** krok po kroku z kontrolą.
1. Moduły ułożone na płytce → dwa zdjęcia prosto z góry (góra i spód, cała płytka, bez lampy)
   → Nextcloud `Telefon-Claude`.
2. Claude robi pomocnika HTML: zdjęcie + nakładka z siatką 2,54, kroki po 1–3 druty,
   widok od spodu w lustrze, przy każdym drucie pomiar omomierzem.
3. Lutujesz jeden krok → zdjęcie → sprawdzenie → dopiero następny krok.

**Zasilanie na stole (brak zasilacza laboratoryjnego):** etapy ESP / SD / CAN z USB‑C laptopa;
12 V (Pololu, przekaźniki) z zasilacza wtyczkowego 12 V ≥ 0,5 A albo aku przez bezpiecznik 1 A.
12–14 V OK, max ~18 V (cewki TQ2). **USB i 12 V nie razem**, dopóki nie sprawdzimy diody
na linii 5 V z USB w Waveshare.

Zasilacz laboratoryjny z ograniczeniem prądu: **12 V / 100 mA** na start. Po każdym
etapie najpierw omomierz (zwarcia 12V–GND, 5V–GND, 3V3–GND), dopiero potem prąd.

### D1. Mechanika
- [ ] Wywierć 4 otwory Ø3 w miejscach z części B (rozstaw 30 × 58,3 mm), przymierz płytkę
      na wewnętrznych słupkach KM-178G. Wkręty do tworzyw ~2,9 × 6–8 mm (otwór słupka Ø2,5).
- [ ] Zaznacz markerem na płytce strefy z części B.
- [ ] Połóż szynę GND (gruby drut) wzdłuż dolnej krawędzi i szynę 3,3 V w środku.

### D2. Zasilanie
- [ ] Wlutuj D1, TVS, C1, przetwornicę, MF-R025, J1 (dwa przewody 0,5 mm² z pętlą
      odciążającą przez otwory + opaska).
- [ ] Omomierz: 12V_F–GND ____ (nie 0), 5V–GND ____ (nie 0).
- [ ] 12 V z zasilacza na J1 → prąd ____ mA (spodziewane < 5), VOUT = ____ V (4,9–5,1).
- [ ] Odwróć biegunowość na 5 s → prąd 0, nic się nie grzeje. Wróć do poprawnej.

### D3. ESP32-C6
- [ ] Wlutuj płytkę ESP (bez podstawek — decyzja usera; **USB-C ku krawędzi**).
- [ ] 5V → `VCC_5V`, GND → GND. Omomierz 3V3–GND ____ (nie 0).
- [ ] Zasilanie → prąd ____ mA (ok. 30–60 z fabrycznym firmware), pin 3V3 = ____ V.
- [ ] USB do laptopa: `esptool --chip esp32c6 write-flash 0x0 wydanie/zoe-logger-pelny.bin`
      (`pip install esptool`). Konsola 115200: `BOOT fw=0.1.1 … karta=BRAK`. Diody jeszcze nie ma —
      to normalne. Błędy CAN w konsoli też normalne (brak transceiverów).

### D4. Karta SD
- [ ] Moduł SD + 4 linie SPI + zasilanie + 100 nF. Karta sformatowana FAT32, pusta.
- [ ] Restart → konsola: `karta=tak`, na karcie pojawia się `zoe.cfg` (wzór) i `zdarzenia.txt`.
- [ ] Wpisz do `zoe.cfg`: `wifi_ssid`, `wifi_haslo`, `http_haslo`, `biurko = 1`. Restart →
      `WIFI polaczone, strona: http://…` → strona otwiera się w przeglądarce, „Karta SD” pokazuje
      wolne miejsce.

### D5. Transceivery CAN
- [ ] Usuń 120 Ω z obu KAmod (A1), wlutuj U1, U2, pull-upy 10k na TX, R 1k do Rs, 100 nF.
- [ ] Połączenia C5. Omomierz: GPIO2–3V3 ≈ 10 kΩ, GPIO10–3V3 ≈ 10 kΩ.
- [ ] **Test z CANable:** H/L CANable → U1 CANH/CANL **i** U2 CANH/CANL (ta sama para,
      tymczasowo drutami), 120 Ω na końcu przy CANable (zworka) i 120 Ω przy U1/U2 (luźny rezystor).
      `sudo ip link set can0 up type can bitrate 500000`, `tools/biurko_test.py ok`.
      Strona: `can0` i `can1` liczą ramki, zdarzenia: `BUDZENIE OK lbc=~800ms`.
- [ ] `biurko_test.py obciazenie` → pobierz log → `biurko_test.py sprawdz <plik>`: 0 brakujących.
      Jeśli są braki: najpierw karta (`szczyt bufora` na stronie), potem zegar SPI.
- [ ] `biurko = 0`, restart → `biurko_test.py ok`: ramki dalej liczone (Rs wysoko, odbiornik żyje),
      a `candump` na laptopie pokazuje błędy ACK (nikt nie potwierdza) = **dowód, że nie nadajemy**.
      Zapisz tę obserwację: ____________________.

### D6. Przekaźniki, terminacja, styk stanu
- [ ] K1, K2, R120, D3, D4, Q1 + R1k/R10k, J2, J3. Połączenia C2 (część) i C3.
- [ ] Omomierz w spoczynku: J2.H–J3.H = 0 Ω, J2.L–J3.L = 0 Ω, J2.H–J2.L = ∞, GPIO4 = wysoko (3,3 V).
- [ ] 12 V na J1, strona: `przekaznik_usterka: false`, czerwona (gdy już będzie) zgaszona.
- [ ] **Test przekaźników:** zewrzyj na chwilę kolektor Q1 do GND drutem (cewki dostają prąd):
      słychać klik, J2.H–J3.H = ∞, J2.H–J2.L = 120 Ω, strona: `ALARM przekaznik zalaczony bez
      polecenia`, w `zdarzenia.txt` wpis. Puść → wszystko wraca, zdarzenie „wrócił do przelotu”.
- [ ] Prąd z cewkami: ____ mA (spodziewane +23).

### D7. Wejścia i kontrolki
- [ ] Łańcuch KL15 (C7), S1 (C7), Q2/Q3 (C2), J5, J6.
- [ ] 12 V na J5.KL15 → węzeł = ____ V (3,0–3,3), strona `kl15: true`, zdarzenie `KL15 ZAL`;
      odłącz → `KL15 wyl`. Przy 12 V na J5 sesja się otwiera (zielona miga 2×/s).
- [ ] J6.3 zwarte do J6.2 → zdarzenie `S1 NASZ`, zielona szybko mruga; rozewrzyj → `S1 NAGRYWARKA`.
- [ ] Tymczasowa zwykła LED z rezystorem 1k między J6.1 a J6.4, potem J6.5: zielona błyska co 3 s
      (czuwa) / miga (sesja); czerwona zgaszona, przy wyjętej karcie 2 błyski.

### D8. Zakończenie płytki
- [ ] Pełny prąd czuwania z Wi‑Fi: ____ mA; bez Wi‑Fi (`wifi_ssid` puste): ____ mA.
- [ ] Omomierz po raz ostatni: 12V–GND, 5V–GND, 3V3–GND ≠ 0; sąsiednie piny ESP bez zwarć.
- [ ] Zdjęcia obu stron płytki do `dok/`. Dopiero teraz lakier (Plastik 70) **omijając złącza,
      USB-C, slot SD i przekaźniki**. Elektrolit i moduły dociśnięte klejem.

---

## Część E — pulpit, puszka, wiązka

### E1. Pulpit w kabinie
- [ ] Obudowa: otwory Ø8 ×3 (kontrolki) + otwór przełącznika. Kolejność od lewej:
      🟡 NASZ · 🟢 PRACA · 🔴 ALARM · S1 (klapka).
- [ ] Kontrolki 12 V: anody razem → żyła J6.1; katody → J6.6 / J6.4 / J6.5. S1 → J6.2 i J6.3.
- [ ] Kabel LiYY 6×0,25: zapisz kolory w C8. Długość do puszki + 0,5 m zapasu.
- [ ] Test na stole przez J6: jak D7, ale prawdziwymi kontrolkami.

### E2. Pigtaile i przedłużka (Yazaki)
- [ ] Zmierz Ø żyły HELU (A2). Za gruba dla niebieskiej uszczelki → pigtaile z FLRY-B 0,35.
- [ ] **Najpierw nasuń uszczelkę na przewód, dopiero potem zaciskaj styk** (po zaciśnięciu nie wejdzie).
      HELU: styk 4415 + niebieska. Piny 1 i 7: styk 4416 + **brązowa 7158-3167-80**. Nie mieszać —
      styk 4415 na przewodzie 0,5 mm² nie obejmie żyły, uszczelka 0,3 mm² nie uszczelni 0,5 mm².
- [ ] Zaciśnij **jeden** styk każdego rodzaju (4415 i 4416) na próbę, zmierz, czy wchodzi w obudowę
      i blokuje się, a uszczelka siedzi równo w gnieździe. Dopiero potem resztę.
- [ ] Pigtail A (do wiązki): obudowa **męska 7282**, długość 30 cm, drugi koniec wolny
      **Bez X/Y** (19.11): CAN baterii po stronie auta nikt nie słucha, przelot tylko wydłużałby
      magistralę BMS o parę spod maski ⇒ gniazda X/Y z zaślepkami, tak jak 2/9/11.
      (do puszki). Numeracja pinów **z wytłoczeń na obudowie** — lustro względem drugiej strony.
- [ ] Pigtail B (do przedłużki): obudowa **żeńska 7283**, 12 styków, 30 cm.
- [ ] Przedłużka ~1 m: **7282 (M) ↔ 7283 (Ż)**, 1:1 wg tabeli A2. HELU i oba przewody 0,5 mm²
      razem w peszlu.
- [ ] **Test 1:1 omomierzem** każdej pary wtyczek: 12× ciągłość pin N↔N, 0× zwarcie N↔sąsiad.
      Pigtail A ↔ pigtail B przez przedłużkę: ____/7 OK (1, 5, 6, 7, 8, 10, 12); X/Y przedłużka ↔ pigtail B: ____/2.
- [ ] Etykiety: „WIĄZKA”, „PAKIET”, strzałki kierunku.

### E3. Puszka
- [ ] Otwory na dławiki (A2): 2× PG11 (lub PG9) + 4× PG7, wszystkie na długiej ściance, która
      będzie **na dole**; PG11 nad kieszeniami, wiercić w połowie wysokości ścianki korpusu.
- [ ] Płytka na wewnętrznych słupkach KM-178G (wkręty 2,9 mm), na próbę.
- [ ] Przeciągnij oba HELU, zasilanie i kabel pulpitu przez dławiki (najpierw nakrętka!), zostaw
      po 15 cm w środku.
- [ ] **Przeloty żyła–żyła** (lut + koszulka termokurczliwa z klejem), wg tabeli A2:
      piny 1 (0,5 mm²), 2/9/11, 3, 4, 5, 8, 10 — prosto; **pin 7 (0,5 mm²) z trzecią żyłą** → J5.KL15;
      **X i Y tylko z pigtaila B** → U2 (pola R/S prawe, skręcone; od 19.11 bez przelotu do wiązki). Piny **6 i 12 nie są przelotem**:
      żyły z pigtaila A → J2, z pigtaila B → J3.
- [ ] Zasilanie: J1 (+) → przewód czerwony 0,5 mm² → oprawka FHAC0001ZXJ z bezpiecznikiem 1 A
      → końcówka oczkowa na klemę (+). J1 (−) → czarny 0,5 mm² → oczko na śrubę masy karoserii.
- [ ] Ekrany HELU → GND (C9). Kabel pulpitu → J6.
- [ ] Wszystkie przewody wewnątrz spięte opaskami; nic nie wisi na lucie.
- [ ] **Test całości na stole:** 12 V na oczka, CANable na wolne styki pigtaila A (piny 6/12)
      albo na J2 — jak D5. Zdjęcia wnętrza do `dok/`. Pokrywa, dławiki dokręcone.

---

## Część F — montaż w aucie

Zasada: **najpierw sama przedłużka bez puszki**, bo wtedy wiemy, że auto jeździ na
naszych złączach, zanim dojdzie elektronika.

- [ ] F1. Pomiary A3 zrobione, X/Y wpisane, pola R/S prawe przylutowane zgodnie.
- [ ] F2. Zapłon wyłączony, odczekaj 5 min (auto śpi). Rozepnij wtyczkę LV przy pakiecie.
- [ ] F3. **Sama przedłużka:** wiązka → przedłużka → pakiet. START: READY? jazda wokół domu 10 min,
      ładowanie 10 min. [ ] działa. Jeśli nie — wina złączy/przedłużki, nie puszki.
- [ ] F4. Wycofaj wiązkę pod maskę w okolice aku (opaski, bez naciągania), zamocuj puszkę
      (antena ku nadkolu, dławiki w dół), poprowadź przedłużkę trasą starej wiązki w peszlu,
      z dala od półosi i drążków.
- [ ] F5. Wiązka → pigtail A; pigtail B → przedłużka → pakiet. **Zasilanie puszki na końcu**:
      masa, potem oczko (+) z bezpiecznikiem.
- [ ] F6. Zielona błyska co 3 s. START → zielona miga, auto READY. Strona (telefon, Wi‑Fi
      garażowe): `can0` i `can1` liczą ramki, zdarzenie `BUDZENIE OK lbc=____ms tlum_bms=____ms`.
      Jeśli `can1` = 0 przy READY → zamień X↔Y na polach R/S prawych.
- [ ] F7. Prąd z aku na postoju po 10 min od zamknięcia: ____ mA (cęgi DC na przewodzie (+) puszki).
- [ ] F7a. **Prąd na pinach 1 i 7** (cęgi DC na przewodzie 0,5 mm² w puszce albo amperomierz szeregowo
      w pigtailu): pin 1 w spoczynku ____ A, przy budzeniu ____ A; pin 7 przy START / załączaniu
      styczników — szczyt ____ A, ustalony ____ A; przy ładowaniu ____ A.
      - pin 7 ≤ 3 A i przewód chłodny → zostaje 0,5 mm²;
      - pin 7 > 3 A albo przewód wyraźnie ciepły → przerobić tylko pin 7 na 0,75 mm² (styki 4417 +
        uszczelki 3168-80 z zapasu), w obu pigtailach i przedłużce;
      - pin 7 > 5 A → stop, wracamy do tematu (granica samego styku RH).
- [ ] F8. Pierwsza noc. Rano przed START: zielona błyska? Po START: `zdarzenia.txt` ma `STOP … cisza`
      z wczoraj i nowy `START`. Pobierz: `python3 tools/pobierz.py http://<ip> --do ~/zoe-bateria/logi/rejestrator`.
- [ ] F9. Po tygodniu: `RAM min` na stronie ____ kB (jeśli < 20 kB — zmniejszamy bufory),
      `utracone` = 0/0, rozmiar logów ____ MB/dzień.

Gotowe. Od tego miejsca zaczyna się zbieranie nagrań do tłumacza.
