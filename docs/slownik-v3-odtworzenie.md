# Słownik v3 — odtworzenie wszystkich nagrań (12.12.2026)

Każde nagranie z auta (obie magistrale: `can0` = auto, `can1` = BMS) przepuszczone przez silnik ze
słownikiem **v2** (`tlumacz-v1`, fw 0.3.0) i **v3** (gałąź `slownik-v3`). Dla każdej ramki starego
tłumacza po stronie auta (155/424/425/445/4AE/4AF/659) budujemy naszą ramkę w tej samej chwili
(`test/odtworz`, „cień efektywny”) i porównujemy **wszystkie bajty**.

- Pomijane: pierwsze 3 s po budzeniu (BMS niegotowy) i ramki, których nasz fw by **nie nadał**
  (`zl_silnik_gotowa`: brak bramki 0x423, BMS milczy, nieświeże źródło) — liczone osobno
  jako „stary nadał, nasz milczałby”.
- Bez nagrań bez starego tłumacza: s01–s05 (biurko/pętla), s18 (stary odcięty), s19 (tylko strona
  auta), s21 (nadawał nasz fw); s06–s12, s16 puste.
- Części `_p2…_p9` sklejane w kolejności (s24 = 9 części, s27 = 3 części).
- Powtórzenie: `make -C test odtworz` → `cat s000NN*.log | ./odtworz /dev/stdin`
  (`ODTWORZ_PRZYKLADY=N` wypisuje N pierwszych rozjazdów każdej ramki).

## Wyniki

| sesja | co | porównań | v2 rozjazd | v3 rozjazd | v3: 155 / 424 / 425 / 445 / 4AE |
|---|---|---:|---:|---:|---|
| s00013 | postój, pierwsze nagranie obu stron | 37897 | 22.96 % | 0.208 % | 77 / 1 / 0 / 1 / 0 |
| s00014 | postój/budzenia | 72881 | 7.30 % | 0.831 % | 602 / 2 / 0 / 2 / 0 |
| s00015 | postój | 34533 | 11.20 % | 1.167 % | 401 / 1 / 0 / 1 / 0 |
| s00017 | budzenia, krótko | 43231 | 17.60 % | 0.051 % | 14 / 4 / 0 / 4 / 0 |
| s00020 | postój, READY | 105557 | 17.37 % | 0.044 % | 36 / 4 / 0 / 6 / 0 |
| s00022 | postój | 31841 | 20.72 % | 0.006 % | 0 / 1 / 0 / 1 / 0 |
| s00023 | budzenie z opóźnieniem 12 s | 51539 | 22.01 % | 1.079 % | 550 / 3 / 0 / 3 / 0 |
| s00024 | ładowanie do 100 % (5 h) | 1620105 | 66.96 % | 0.987 % | 15809 / 112 / 5 / 57 / 0 |
| s00025 | postój po ładowaniu | 18700 | 86.74 % | 0.032 % | 0 / 2 / 0 / 4 / 0 |
| s00026 | postój | 18508 | 87.82 % | 0.000 % | 0 / 0 / 0 / 0 / 0 |
| s00027 | jazda + usypianie | 697057 | 60.94 % | 0.860 % | 5856 / 117 / 2 / 22 / 0 |
| s00028 | usypianie/budzenia | 48644 | 22.79 % | 0.448 % | 216 / 1 / 0 / 1 / 0 |

| ramka | porównań | v2 rozjazd | v3 rozjazd | stary nadał, nasz milczałby |
|---|---:|---:|---:|---:|
| 155 | 2121902 | 1222874 (57.63 %) | 23561 (1.110 %) | 897 |
| 424 | 212166 | 90771 (42.78 %) | 248 (0.117 %) | 75 |
| 425 | 212235 | 210548 (99.21 %) | 7 (0.003 %) | 6 |
| 445 | 212235 | 90693 (42.73 %) | 102 (0.048 %) | 6 |
| 4AE | 7320 | 5 (0.07 %) | 0 (0.000 %) | 5 |
| 4AF | 7320 | 0 (0.00 %) | 0 (0.000 %) | 0 |
| 659 | 7320 | 0 (0.00 %) | 0 (0.000 %) | 0 |
| **razem** | 2780493 | 1614891 (58.08 %) | 23918 (0.860 %) | 989 |

## Co zmienia v3 (i skąd rozjazd v2)

| reguła v3 | v2 | dowód |
|---|---|---|
| SOC = 0x381 bity 38–51 (14 b), 0x3FFF = brak | 13 b od 39 → przekręcał się przy 81,92 %; 155.B4-5 zera powyżej | s24: bit 38 0→1 przy 81,91 %; s25/s26/s27: v2 155 = 100 % / 67 % rozjazdu, v3 ≈ 0 |
| 424.B6 = 445.B2 = mapa 423.B4: 5D→55, B2→AA | HB z zegara (co 0,5 s), faza losowa | 42,7 % → 0,05–0,12 % |
| 425.B0[7:1] = mapa 426.B1&E0: 00→24, 60→2A, A0→0A | stała 2A | 99,2 % → 0,003 % |
| 425.B0[0]:B1 = 0x381 bity 52–60 (energia 0,1 kWh/bit), 1FE przed ważnym 381 | stała FE | j.w. |
| 4AE = FE×8 (BMS tuż po budzeniu) = brak danych | kopiowane do auta | stary nigdy nie przekazuje FE (9/9 przypadków) |

## Resztkowy rozjazd v3 (0,86 %) — rozbiór

1. **155.B2 / B7 (prąd / napięcie, młodsze bajty) — 98 % reszty.** Moment próbkowania, nie
   kodowanie: s27, 532 234 ramek 155 — prąd zgodny z bieżącą 0F8 w 526 555, z **poprzednią** 0F8
   (10 ms wcześniej) w 5 596, z żadną z 6 ostatnich w 72; napięcie: 531 386 / 808 / 35.
   Stary tłumacz bierze czasem 0F8 sprzed jednej ramki (inny takt). Bez znaczenia dla auta.
2. **155.B5 / B4-5 (SOC)**, **424.B4 / B7 (Tmin / Tmax z 612)**, **425.B1 (energia)** —
   pojedyncze ramki na zmianie wartości źródła (ta sama przyczyna: chwila próbkowania).
3. **424.B6 / 445.B2 (HB)** — ok. 100 ramek na 212 tys.: ramka 424/445 wypada w tej samej ms co
   przełączenie 423.B4; stary i nasz widzą różną wersję wyzwania.
4. **424.B0 = 0x12 zamiast 0x11** — 5 ramek w s24 (t ≈ 13213 s, koniec ładowania), jedyne takie
   zdarzenie we wszystkich nagraniach. **Nie odwzorowane** (za mało danych, żeby zgadywać regułę).
5. **„Stary nadał, nasz milczałby” (989 ramek)** — budzenia, w których BMS jeszcze milczy dłużej niż
   okno 3 s (s24 t≈900 s: start z opóźnieniem 114 s, s17/s23 podobnie). Stary nadaje wtedy
   wypełniacze (`FF CF FF 54 FF F8 0C CC`), nasz fw celowo nic (żadnych nieaktualnych danych).
   Nasz fw sam budzi BMS (373), więc w aucie ten stan powinien być krótszy.
