# Tłumacz CAN Zoe ph1 ↔ ZE50 — wersja 1 (słownik v2 → v3, fw 0.3.0 → 0.4.0)

Data: 2026-12-06. Podstawa: pierwsze nagrania obu magistral starego tłumacza w aucie
(`s00013`, `s00014`, `s00015` z 06.12.2026). Weryfikacja: `test/odtworz` liczy „cień" — składa
nasze ramki z danych ZE50 i porównuje bajt w bajt z tym, co naprawdę nadał stary tłumacz.

## Co to robi

W trybie **NAGRYWARKA** puszka tylko słucha i liczy cień (ile nasza ramka różni się od starej).
W trybie **NASZ** (przekaźnik K1 rozcina stary tłumacz od auta) puszka sama nadaje autu ramki
baterii ph1 zbudowane z broadcastu ZE50, a na stronie BMS w razie potrzeby budzi ZE50 ramką `0x373`.

Słownik jest tablicą w C (`main/slownik_zoe.c`), silnik (`main/core/silnik.c`) nie wie nic o Zoe.

## Wynik `odtworz` (cień) na nagraniach

> **Od słownika v3 (12.12.2026) bez bajtów-wyjątków** — aktualne wyniki na wszystkich nagraniach:
> `docs/slownik-v3-odtworzenie.md`. Tabela niżej to stan v2.

Cień **efektywny** = porównanie poza oknem startu (3 s po budzeniu, gdy BMS jeszcze nadaje `FFFF`)
i bez bajtów-wyjątków (heartbeat, nierozszyfrowane `0x425` B0/B1):

| nagranie | 155 | 424 | 425 | 445 | 4AE | 4AF | 659 |
|---|---|---|---|---|---|---|---|
| s00013 | 0,48 % | 0 | 0 | 0 | 0 | 0 | 0 |
| s00014 | 1,04 % | 0 | 0 | 0 | 0 | 0 | 0 |
| s00015 | 1,20 % | 0 | 0 | 0 | 0 | 0 | 0 |

Liczby są identyczne przed i po przejściu SOC na kodowanie całkowite (4·raw): błąd floatów dotyczył
665 z 8192 wartości raw (np. 6405 → 25619 zamiast 25620), a w nagraniach SOC trzymał się 55–59 %
poza nimi — test wyczerpujący po całym zakresie 13 b przechodzi. W pełnym cieniu `0x155` B0 ma ~99 %,
bo w fazie startu BMS nadaje `382.B1 = 0xFF` (marker „brak danych"), który stary tłumacz przepisuje
na `0xFF`, a my ucinamy limitem `max_regen_kw` — to część „momentu startu".

`424/425/445/4AE/4AF/659` zgadzają się **co do bajtu**. Rozjazd `0x155` (≈1 %) to wyłącznie szybkie
pola z broadcastu: B2 (prąd) i B4-5 (SOC) różnią się o ±1 LSB, bo stary tłumacz próbkuje `0x0F8`/`0x381`
w innej fazie 10 ms niż my (jitter próbkowania), plus placeholder zimnego startu wyciekający tuż za
okno 3 s. To nie jest błąd formuły — przy tej samej chwili próbki wartości są identyczne.

## Słownik v2 — źródło każdego bajtu

Pewność: **P** = zweryfikowane na 99–100 % ramek; **Z** = zgadnięte / przybliżone.

### Ramki do auta (can0, zestaw AUTO)

**`0x155`** co 10 ms, DLC 8:
| bajt | wartość | źródło | pewność |
|---|---|---|---|
| B0 | `round(1,5 × min(382.B1, limit))` | kopia skalowana z ZE50 `0x382` B1 (rampa startowa idzie z BMS); ten sam limit `max_regen_kw` co `424.B2` | P (26733/26739) |
| B1 górny nibble | `0x8` | stała | P |
| B1[3:0]:B2 | `2000 + floor(4·I)` | prąd z `0x0F8` | P |
| B3 | `0x54` | stała | P |
| B4-5 | `4 × SOC_raw` | kopia całkowita `0x381` bity 38–51 (14 b, od v3; 13 b przekręcało się przy 81,92 %) ×4 (0,0025 %/bit) — bez floatów, dokładnie | P |
| B6-7 | `floor(U × 2)` = `floor(raw/40)` | napięcie z `0x0F8` (0,5 V/bit); dokładność sprawdzona na całym zakresie 16 b | P |

**`0x424`** co 100 ms, DLC 8:
| bajt | wartość | źródło | pewność |
|---|---|---|---|
| B0 | `0x11` | stała | P |
| B1 | `0x40` | stała | P |
| B2 | `min(382.B1, max_regen_kw/0,5)` | kopia ZE50 `0x382` B1 (0,5 kW/bit), ucinana limitem z cfg | P (2644/2652) |
| B3 | `floor(limit_rozładowania/2)` | `0x381` bity 28–37 ×0,25 kW, ucinane `max_rozlad_kw` | P |
| B4 | Tmin+40 | kopia ZE50 `0x612` B2 | P (wartość stała w nagraniach) |
| B5 | `0x66` (SOH 102 %) | stała | P |
| B6 | heartbeat: odpowiedź na `0x423` B4 (5D→55, B2→AA) | mapa (v3; do v2 zegar co 500 ms, faza losowa) | P (s24/s27: ~100 %) |
| B7 | Tmax+40 | kopia ZE50 `0x612` B1 | P |

**`0x425`** co 100 ms, DLC 8:
| bajt | wartość | źródło | pewność |
|---|---|---|---|
| B0[7:1] | stan: `0x426` B1 & E0 → 00→`24`, 60→`2A`, A0→`0A` (bajt) | mapa (v3) | P (99,97 %) |
| B0[0]:B1 | 9 b = `0x381` bity 52–60 (energia, 0,1 kWh/bit); `0x1FE` zanim `0x381` jest ważne | kopia z wartością zastępczą (v3) | P |
| B2-3 | `44 9C` | stałe | P |
| B4-7 | `3E 27 2D 12` | stałe (fałszywe ogniwa 3750/3740 mV) | P |

**`0x445`** co 100 ms, **DLC 7**: `80 55 [HB] 65 04 82 00`. B2 = ten sam heartbeat co `0x424` B6 (od v3 odpowiedź na `0x423` B4). P.
(W słowniku v1 ramka miała błędny DLC 8 — poprawione.)

**`0x4AE`** co ~2,9 s, DLC 8: **kopia całej ramki `0x4AE` z BMS**. Nie nadajemy, dopóki BMS jej nie
przyśle. P (100 % zgodności z `0x4AE` BMS).

**`0x4AF`** co ~2,9 s, DLC 5: `65 3C 4B 64 00` — **stała**. Nie da się jej wywieść z `0x4AF` BMS
(`65 40 4B 7F E0 40 00`): wspólne tylko B0 i B2. P (stała w nagraniach).

**`0x659`** co ~2,9 s, DLC 4: `26 01 57 12` — stała. P.

### Ramki do BMS (can1, zestaw BUDZENIE_BMS, tylko w NASZ gdy `budz_bms=1`)

**`0x373`** co 100 ms, DLC 8: `C1 40 [423.B4] [423.B6] 00 00 00 20`. B2/B3 = kopia bajtów budzenia
`0x423` B4/B6 z auta (na zmianę `0x5D`/`0xB2` co 500 ms). P (100 % zgodności z `0x373` starego).
Stary tłumacz **nie nadaje** `375/376/0EE/5F8/6BF` — usunięte z v2 (v1 miał wersję Battery-Emulator).

### Odczyty UDS (opcjonalne, `uds_bms=1`)
`soc_uzyt 9002, soh 9003, u_pak_uds 9005, t_sr/min/max 9012-9014, p_lad 9018, p_regen 900E,
p_rozlad 900F, i_pak_uds 925D, koniec_lad 9019, u_12v 9011`. Dekodowane biernie. Prąd i SOC do ramek
ph1 idą z broadcastu, więc UDS jest domyślnie wyłączony (mniej ruchu na X/Y).

## Co rozszyfrowano w tej iteracji

- **Prąd** `0x0F8`: `I = ((B4&0x7F)<<8 | B5 − 16000)/32` A; plus = ładowanie. Stary tłumacz liczy
  `2000 + floor(4·I)` do `0x155` (floor, nie round; sprawdzone na 55 k ramek).
- **SOC** `0x381` bity 38–51 (14 b od v3) ×0,01 %; **limit rozładowania** bity 28–37 ×0,25 kW (= 105,75 kW w stanie
  ustabilizowanym) → `0x424` B3 = `floor(limit/0,5)`.
- **Regen** (`0x424` B2 i `0x155` B0) pochodzi z `0x382` B1 — stary tłumacz go kopiuje (B2) i skaluje
  ×1,5 (B0). **Rampa startowa 04→22 pochodzi z samego BMS** (`0x382` B1 rośnie co 100 ms), nie z tłumacza.
- **Temperatury** (`0x424` B4/B7) = kopia `0x612` B2/B1. W nagraniach `0x612` = `3C 29 28 1F` stałe
  (Tmax 0x3C−40=20 °C? Tmin 0x29−40=1 °C — wartości nie zmieniały się, interpretacja niepotwierdzona),
  dlatego kopiujemy surowe bajty zamiast dekodować na °C.
- **`0x4AE/0x4AF/0x659`** na can0 są od starego tłumacza: `4AE` to kopia `4AE` z BMS, `4AF`/`659` to
  jego własne stałe. Pojawiają się ~4 s po budzeniu, co ~2,9 s.
- **Opóźnienie `0x0F8`→`0x155`**: mediana 10,1 ms = jeden okres `0x155`, czyli stary używa najświeższej
  `0x0F8` (brak buforowania).
- **Usypianie**: po `0x423` B0=00 stary jeszcze przez ~3 s dosyła `0x423`/`0x373`, potem BMS milknie
  (`0x0F8` znika ~3,1 s po B0=00). ZE50 bez `0x373` zasypia — dlatego nasz tłumacz przestaje nadawać
  w ≤1 s po zaniku `0x423` (strażnik bramki).
- **UDS przy budzeniu**: przy KAŻDYM budzeniu stary tłumacz robi `10 03` → `14 FF FF FF` na `18DADBF1`,
  czyli **kasuje wszystkie DTC w BMS**. My tego nie robimy (poza zakresem v1).

### Czego NIE rozszyfrowano
- **`0x425` B0/B1** — wolnozmienny licznik/stan. B0 wysokie bity zależą od `0x423` B5 (ładowanie/jazda),
  B1 rośnie przy ładowaniu (06→0B przez 3 min w s15) jak licznik Ah/energii. Brak czystej formuły z
  broadcastu → stała (B0=0x2A dla jazdy, B1=0xFE). Auto przyjmowało te bajty od starego; czy wymaga
  dokładnego licznika — nie wiemy (ryzyko v1).
- **Sekwencja startowa `0x155`** (placeholder `FF…`, SOC=`FFF8`, U=`0CCC`, potem 1 s SOC=100 %):
  występuje, **gdy BMS nadaje jeszcze `FFFF`** (zimny rozruch do ~0,6 s), a nie zależy od czasu snu.
  Po krótkim śnie (s15, 23 s) BMS ma dane od razu i tej sekwencji nie ma. Nasz tłumacz, mając dane
  BMS od pierwszej ramki, nadaje od razu wartości prawdziwe — to świadome odstępstwo (udokumentowane
  jako „moment startu"); w cieniu objawia się jako ~1 % rozjazdu `0x155` w pierwszych ~3 s po zimnym budzeniu.

## Odpowiedzi na pytania właściciela

### (a) Czy w trybie NASZ stary tłumacz będzie się budził i przeszkadzał?

Częściowo tak — i puszka to wykrywa.
- **KL15 (pin 7) i KL30 (pin 1) dochodzą do pakietu ZAWSZE**, bez przełączania. Stary tłumacz w pakiecie
  dostaje więc zasilanie i może próbować wstać niezależnie od K1.
- **`0x423` z auta NIE dochodzi** do wyjścia ph1 starego tłumacza, bo K1 rozcina piny 6/12. Stary nie ma
  więc sygnału „budź" od EVC po stronie auta. Ale stary słucha strony BMS (X/Y) — tam jego `0x373` i UDS
  są słyszalne i tam nic nie jest rozcięte.
- **Jego ramki ph1 (`155/424/…`) trafiają w odcięty odcinek** między K1 a pakietem i nie docierają do
  auta ani do U1 — auto ich nie zobaczy.
- **Na parze X/Y (U2) stary tłumacz może nadawać `0x373` i UDS równolegle z nami.** Puszka to wykrywa:
  obce `0x373` lub `0x18DADBF1` na U2 w trybie NASZ → zdarzenie `OBCY TLUMACZ`, czerwona dioda ciągła,
  ntfy, liczniki na stronie („obcy tłumacz 373/UDS/puste"), a w logu **treść obcej ramki** (`C140xxyy`),
  żeby po teście było widać, co stary naprawdę nadaje.
- Domyślnie **`budz_bms=1`** (sami budzimy ZE50 kopią `0x423`) i **`budz_ustap=1`**: ustępujemy staremu
  **tylko wtedy, gdy jego `0x373` niesie ważne budzenie** (B2 i B3 ∈ {`B2`,`5D`}) — wtedy ZE50 i tak jest
  budzone, a dwa źródła `0x373` na jednej parze to kolizja. Stary bez `0x423` (K1 rozcięty) nadaje
  najpewniej `C1 40 FF FF …` (kopia „brak 423", jak jego pierwsza ramka po budzeniu) — takie **puste
  `0x373` nie wycisza naszego**: nadajemy dalej, bo inaczej BMS dostałby same FFFF i mógłby nie wstać albo
  usnąć. Jeśli stary milknie (>1 s), wracamy do nadawania. `budz_ustap=0` wymusza nasze `0x373` zawsze.

Wniosek: stary tłumacz nie przeszkodzi autu (jest odcięty od strony auta), ale może współnadawać na X/Y.
Puszka ustępuje mu tylko z ważnym budzeniem, przy pustym nadaje swoje, i w obu wypadkach alarmuje,
żebyś wiedział, że stary wstał (to też sygnał, że K1 trzyma).

### (b) Jaka jest szansa, że auto pojedzie na nowym tłumaczu, i czego nie wiemy?

Ramki w stanie ustabilizowanym (postój, READY, grzanie, ładowanie AC) odwzorowane co do bajtu na trzech
nagraniach — to mocna podstawa. Ryzyka:
- **Brak nagrania jazdy z dużym prądem** (w nagraniach max −8,5 A grzania, ±24 A ładowania). Nie wiemy,
  jak zachowują się pod obciążeniem: limit rozładowania `0x424` B3 (czy rośnie powyżej 105 kW),
  regen `0x424` B2, oraz prąd w `0x155` przy kilkudziesięciu amperach. Formuły są liniowe i powinny
  skalować się dobrze, ale to niesprawdzone.
- **`0x425` B0/B1** — nierozszyfrowany licznik. Jeśli EVC go kontroluje (mało prawdopodobne, ale możliwe),
  stała może dać ostrzeżenie. Do obserwacji w NAGRYWARCE podczas jazdy.
- **Sekwencja startowa** — nadajemy prawdziwe wartości od razu zamiast placeholdera. Jeśli EVC oczekuje
  narastania (SOC 100 % → prawdziwy), może zareagować. Niesprawdzone na żywym aucie.
- **Temperatury** kopiujemy surowe; jeśli w mrozie/upale `0x612` się zmieni, przekażemy to wiernie.
- Regen przechodzi przez `max_regen_kw` (domyślnie 50 kW, ZE50 podaje 17 kW) — ucięcie regenu w jeździe
  nie było testowane; gdyby auto reagowało źle na nagłe zmiany, limit można obniżyć w cfg.

Szacunek: duża szansa, że auto wstanie do READY i pojedzie spokojnie (ramki statyczne i wolnozmienne są
pewne). Największa niewiadoma to zachowanie pod prądem jazdy i reakcja EVC na `0x425` B0/B1 oraz na brak
sekwencji startowej. Dlatego **najpierw jazda w NAGRYWARCE z cieniem**, zanim przełączysz tryb.

## fw 0.4.0 (12.12.2026) — co się zmienia w aucie

- **Bateria nie wstała = S1 działa od razu.** Gdy w bieżącym budzeniu minie `alarm_s` (teraz 3 s)
  od pierwszego `0x423`, a `0x0F8` nie przyjdzie, przełożenie S1 na NASZ przełącza od razu, bez
  czekania na sen (droga 1 i 2 niżej stają się zapasowe). Wyjście z NASZ dalej tylko w śnie auta.
- **Sterowanie AUTOMAT** (`sterowanie = automat`, z telefonu): S1 ignorowany, każde budzenie w
  NAGRYWARCE; gdy bateria nie wstanie w `alarm_s`, puszka sama przechodzi na NASZ do uśnięcia auta.
- **Kontrolka „kto tłumaczy”** (`tlumaczy`: nasz / stary / nikt / konflikt / sen) i **log każdego
  konfliktu** (zdarzenie co najwyżej 1/s na magistralę z danymi ramki i liczbą od poprzedniego wpisu;
  `konflikty`, `konflikt_ost` w `/api/stan`).
- **Test hipotezy „stary nie nadaje bez ramki od auta”:** stary żyje (NAGRYWARKA, `tlumaczy = stary`)
  → przełącz na NASZ (w śnie albo, przy martwej baterii, od razu) → patrz na `konflikty` i
  `tlumaczy` (NASZ = zero obcych ramek) → z powrotem NAGRYWARKA → czy `tlumaczy = stary`. Jeśli stary
  żyje przed i po, a w NASZ `konflikty` nie rosną — mocna teoria, że bez `0x423` milczy.
- Poprawki Astry (06.12, „wariant b”): znacznik FF/7F/3FFF/FE kasuje wartość od razu; zanik źródła
  kopii (382/612/0F8) przy żywym BMS = alarm „wstrzymana” zamiast cichej przerwy w 155/424.
- Wi‑Fi: AP `Zoe-tlumacz` zawsze przy zapłonie; radio nie gaśnie 10 min po ostatnim pobieraniu;
  pobieranie kawałkami `od`/`ile`. Po OTA ustaw `alarm_s = 3` (NVS ma 5 ze starego wzoru).

## Plan testów krok po kroku (dla właściciela)

> Puszka jest na przedłużce złącza LV. S1 na pulpicie wybiera tryb (NASZ = zwarty do masy). Firmware
> przełącza tryb tylko, gdy auto śpi (chyba że wystartuje już z S1=NASZ). Pad ESP = przelot fabryczny.

1. **OTA 0.3.0 w trybie NAGRYWARKA.** S1 w pozycji NAGRYWARKA. Wgraj `wydanie/zoe-logger.bin` przez
   stronę (http://192.168.0.175 albo zoe.local), przy uśpionym aucie. Sprawdź na stronie: `fw 0.3.0`,
   `słownik v2`, tryb Nagrywarka, brak alarmów.
   **Konfiguracja po OTA:** cfg płytki leży w NVS jako tekst z czasów 0.2.x i zawiera linię
   `budz_bms = 0` ze starego wzoru — nowa wartość domyślna jej NIE nadpisze. Na stronie cfg ustaw
   `budz_bms = 1`, `uds_bms = 0`, dopisz `budz_ustap = 1` i `bez_nadawania = 0`, zapisz.
2. **Jazda z cieniem.** Pojeźdź normalnie (różne prądy, regen, ładowanie). Na stronie sekcja **Cień**:
   `155/424/425/445` mają mieć ~100 % na wszystkich bajtach (od słownika v3 także heartbeat i `0x425` B0/B1;
   wyniki na wszystkich nagraniach: `docs/slownik-v3-odtworzenie.md`). Zgraj nagranie z karty i przepuść `test/odtworz nagranie.log` — cel: zero rozjazdów
   w „CIEN EFEKTYWNY" poza `0x155`. Jeśli coś odstaje, popraw słownik na PC i powtórz (nie ruszaj auta).
3. **NASZ bez nadawania na postoju (test).** W cfg ustaw `bez_nadawania=1`, zapisz, uśpij auto, przełącz
   S1 na NASZ. Puszka rozetnie K1, ale **nie będzie nadawać** (ani do auta, ani `0x373`, ani UDS, niezaleznie od `budz_bms` i `uds_bms`). Obserwuj: czy
   stary tłumacz (w pakiecie) sam odzywa się na X/Y — na stronie liczniki „obcy tłumacz 373/UDS/puste",
   alarm `OBCY TLUMACZ`, a w zdarzeniach treść jego `0x373` (`C140B2B2`/`C1405D5D` = budzi mimo braku
   `0x423`; `C140FFFF` = żyje, ale nie budzi). To mówi, jak stary zachowuje się odcięty od auta.
   Od fw 0.4.0: gdyby po stronie auta pojawiła się pełna obca `0x155` (stary nadal dociera do auta),
   to kolizja — alarm „kolizja CAN, sprawdź K1”, kontrolka `KONFLIKT` — a nie „STARY”.
   Po teście wróć na `bez_nadawania=0`.
4. **NASZ na postoju do READY.** `bez_nadawania=0`, `budz_bms=1` (domyślne). Przy uśpionym aucie S1 na
   NASZ. Wsiądź, włącz zapłon. Puszka: po pierwszym `0x423` nadaje `0x373`, czeka na pierwsze ramki BMS
   (karencja `bms_cisza_ms`=0,5 s — bez fałszywego alarmu), potem rusza z `155/424/…` do auta. Sprawdź, czy
   auto dochodzi do READY, czy kontrolki baterii są normalne, czy na stronie prąd/SOC/napięcie żyją i czy
   nie ma alarmów (BMS milczy, kolizja, obcy tłumacz).
5. **Krótka jazda koło domu** z pasażerem na stronie. Wolno, blisko domu. Pasażer patrzy na prąd, napięcie,
   SOC, opóźnienie odbiór→nadanie, kolizje. Przy czymkolwiek niepokojącym — punkt 6.
6. **Gdy coś pójdzie źle.** Przełóż S1 z powrotem na NAGRYWARKA (przy okazji najbliższego postoju/snu;
   w jeździe żądanie poczeka, zielona dioda mruga szybko). Natychmiastowe obejście: **pad zasilania ESP
   lub wyjęcie puszki** — K1 bez prądu wraca do przelotu fabrycznego i stary tłumacz znów łączy auto z
   pakietem bezpośrednio. Czerwona dioda ciągła = usterka przekaźnika / kolizja / żywy stary tłumacz.

## Awaryjnie: stary padł, auto stoi

Objaw: auto budzi (`0x423` idzie), ale bateria nie wstaje — brak READY, na stronie puszki (NAGRYWARKA)
alarm „Bateria nie wstała" (3 błyski czerwonej), zero ramek `0x0F8` od BMS albo brak `155/424` od starego.

**Zmiana trybu działa tylko, gdy auto śpi** (KL15 wyłączone **i** 30 s ciszy na obu magistralach,
`cisza_s`). Po awarii EVC potrafi długo nadawać `0x423`, więc są dwie drogi.

**Droga 1 — uśpić auto, potem S1.**
1. Zapłon wyłącz, wyjmij kartę/klucz, zamknij auto pilotem i odejdź (nie otwieraj klapki ładowania —
   budzi). Nie podłączaj kabla ładowania.
2. Czekaj. Po `0x423` B0=00 EVC milknie w ~1–3 s, potem puszka liczy 30 s ciszy. Zwykle 1–2 min; po awarii
   może trwać dłużej — patrz na diody/stronę, nie na zegarek.
3. Po czym poznać sen: **zielona dioda z mrugania 2×/s (nagrywa) przechodzi w krótki błysk co 3 s**
   (czuwa); na stronie `auto śpi`, sesja „czuwa". Dopiero wtedy przełóż **S1 na NASZ**.
4. Zmiana trybu: żółta dioda (cewka K1) zapala się, w zdarzeniach `TRYB NASZ`, ntfy „Zoe: tryb NASZ".
   Jeżeli zielona **mruga szybko** — żądanie czeka, bo auto jeszcze nie śpi; nie ruszaj nic, poczekaj.
5. Wsiądź, włącz zapłon. Przebieg jak w kroku 4 planu testów.

**Droga 2 — start puszki od razu w NASZ (gdy auto nie chce zasnąć).**
Firmware przy starcie z S1 w pozycji NASZ **wchodzi w NASZ natychmiast, bez czekania na sen**
(`core/tryb.c`: pierwszy tick maszyny trybu akceptuje żądanie S1 także przy nieśpiącym aucie; `main.c`
startuje kolejno: karta + import `zoe.cfg` → oba węzły CAN → tłumacz → maszyna trybu → sieć).
1. Przełóż **S1 na NASZ** (puszka jeszcze działa w NAGRYWARCE — żądanie czeka, zielona mruga szybko).
2. **Wyjmij bezpiecznik 1 A puszki i włóż z powrotem** (zanik zasilania = restart ESP; przekaźniki bez
   prądu = przelot fabryczny, nic się nie dzieje z autem).
3. Co się dzieje po włożeniu (ok. 0,5 s): ESP startuje z REL=0, czyta cfg z NVS/karty, podnosi węzły CAN
   w nasłuchu, startuje tłumacz, a maszyna trybu na pierwszym ticku widzi S1=NASZ → załącza K1/K2 →
   czeka ≤200 ms na potwierdzenie styku K2b → Rs nisko, węzeł AUTO normalny (ACK), węzeł BMS normalny
   (bo `budz_bms=1`) → nadawanie włączone, o ile `bez_nadawania=0`.
   `bez_nadawania=1` blokuje wszystkie transmisje, także budzenie i UDS. Żółta dioda świeci. Brak potwierdzenia styku = usterka →
   przelot, czerwona ciągła, zmień S1 i spróbuj ponownie.
4. Od tej chwili: na każdy `0x423` z auta puszka nadaje `0x373` do ZE50; gdy BMS się odezwie (`0x0F8`),
   rusza `155/424/425/445/4AE/4AF/659` do auta. Jeśli BMS nie odezwie się w 0,5 s od pierwszego `0x423`
   — alarm „BMS milczy" (3 błyski, ntfy) i puszka **nie nadaje** do auta nieaktualnych wartości.
5. Włącz zapłon (albo jeśli EVC cały czas budził — już trwa). Patrz: READY, kontrolki baterii, na stronie
   żywe prąd/SOC/napięcie, `nadaje`, zero alarmów.

**Po czym poznać, że działa.** Żółta dioda świeci (NASZ), zielona mruga 2×/s (sesja), czerwona zgaszona.
Strona: tryb **NASZ**, `nadaje`, „ramki z BMS" i „do auta" rosną, sygnały `u_pak/i_pak/soc` z wiekiem
w ms (nie na czerwono), brak banera alarmu. Auto: READY i normalny wskaźnik baterii.

**Jak wrócić do NAGRYWARKI.** S1 na NAGRYWARKA; zmiana wykona się, gdy auto zaśnie (jak wyżej) —
żółta gaśnie, zdarzenie `TRYB NAGRYWARKA`. Natychmiast: S1 na NAGRYWARKA + bezpiecznik 1 A wyjmij/włóż
(start z S1=NAGRYWARKA = przelot od razu). Ostatecznie: wyjęcie puszki/przedłużki = przelot fabryczny.

## Reguły bezpieczeństwa w NASZ (fw 0.3.0)
- Nadajemy tylko, gdy auto budzi (`0x423` w ostatniej sekundzie) **i BMS żyje** — żywotność liczona
  **wyłącznie z telemetrii BMS** (ramki z sygnałami lub źródła kopii: `0F8/381/382/4DB/612/4AE`), nigdy
  z obcego `0x373`, UDS starego tłumacza, RTR ani nieznanych ID. Przed pierwszą ramką BMS po budzeniu do
  auta nie idzie nic; `0x373` do BMS idzie.
- **Świeżość źródeł kopii:** ramka z polem-kopią wychodzi tylko, gdy jej źródło odebrano niedawno:
  `0x382` ≤ 1 s, `0x381` ≤ 0,5 s, `0x612` ≤ 2,5 s (okres 1 s), `0x423` ≤ 1 s (jak bramka), `0x4AE` ≤ 10 s.
  Nieświeże źródło = ramka **nie wychodzi** (np. gdy `0x382` zamilknie, `0x155`/`0x424` ustają, choć `0x0F8`
  płynie). Cache źródeł jest czyszczony przy każdym nowym budzeniu (pierwsze `0x423` po >1 s ciszy) i przy
  wejściu w NASZ — nic z poprzedniej sesji nie wchodzi do nowych ramek.
- Do cache trafia tylko ramka pokrywająca wszystkie kopiowane pola (`0x423` ≥ 7 B — a bramkę otwiera tylko
  8 B; `0x4AE` = 8 B; `0x382` ≥ 2 B; `0x612` ≥ 3 B). Krótsza/RTR/29-bit jest odrzucana, zostaje ostatnia dobra.
- `max_regen_kw` ucina kopiowany regen w `0x424` B2 **i** w `0x155` B0 (to samo źródło `382.B1`, 1,5×):
  B0 jest limitem mocy ładowania, który EVC stosuje do rekuperacji — gdyby ucinać tylko B2, B0 dalej
  obiecywałby autu więcej. `max_rozlad_kw` ucina `0x424` B3 jak dotąd.
- **Karencja po budzeniu:** alarm „BMS milczy" dopiero, gdy od pierwszego `0x423` minie `bms_cisza_ms`
  bez ramki BMS (ZE50 odzywa się ~40 ms po `0x373`; bez karencji każdy zimny start dawał fałszywy alarm).
- Kolizja (obca ramka z naszym ID) i żywy stary tłumacz na U2 → czerwona ciągła + ntfy + log z treścią.
- Przeterminowany sygnał zostaje w ramce z flagą na stronie; całkowita cisza BMS = stop nadawania.

## Konfiguracja (nowe/zmienione klucze)
```
budz_bms = 1         # w NASZ sami budzimy ZE50 (0x373 = kopia 423.B4/B6); bez tego martwy stary = auto stoi
budz_ustap = 1       # ustepujemy staremu TYLKO przy jego 0x373 z waznym budzeniem (B2/5D); puste FFFF nie wycisza
max_regen_kw = 50    # ucina regen 424.B2 i 155.B0 (zrodlo 382.B1, 0,5 kW/bit); ZE50 podaje 17 kW w nagraniach
max_rozlad_kw = 150  # ZE50 podaje do ~106 kW; 8-bitowe pole 424.B3 scina fizycznie na 127,5 kW
bms_cisza_ms = 500   # cisza BMS = stop nadawania + alarm; tyle samo trwa karencja po budzeniu
```
Reszta jak w specyfikacji (`uds_bms=0`, `bez_nadawania=0`).

## Pliki
- słownik: `main/slownik_zoe.c` (wersja 2); silnik: `main/core/silnik.c`, `main/core/slownik.h`
- tryb/sieć/strona: `main/tlumacz.c`, `main/wejscia.c`, `main/siec.c`, `main/strona.html`
- testy PC: `make -C test`; odtwarzanie: `test/odtworz nagranie.log [nasz.log]`
- binarki: `wydanie/zoe-logger-pelny.bin` (0x0), `wydanie/zoe-logger.bin` (OTA), `wydanie/SHA256SUMS`
