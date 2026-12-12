# Rejestrator i tłumacz CAN Zoe — fw 0.4.0 (słownik v3)

Puszka między wiązką auta (Zoe ph1, EVC) a pakietem ZE50 52 kWh ze starym tłumaczem w środku.
Dwa tryby, wybierane przełącznikiem **S1** w kabinie (`sterowanie = puszka`, domyślnie) albo
automatycznie (`sterowanie = automat`, ustawiane z telefonu — patrz „Sterowanie” niżej):

| tryb | przekaźniki K1/K2 | strona auta (U1) | strona BMS (U2) |
|---|---|---|---|
| **NAGRYWARKA** | wyłączone (przelot fabryczny) | nasłuch | nasłuch |
| **NASZ** | załączone (stary tłumacz odcięty, 120 Ω wpięte) | nadaje ramki baterii ph1 | nasłuch; UDS gdy `uds_bms=1`; budzenie ZE50 gdy `budz_bms=1` |

W obu trybach: nagrywanie obu magistral na kartę (candump), strażnik budzenia, strona WWW.
W NAGRYWARCE silnik liczy **cień**: z ramek BMS buduje ramki, które byśmy nadali, i porównuje
bajt po bajcie z tym, co naprawdę nadał stary tłumacz — to główne narzędzie do dogrywania słownika.

## Słownik

`main/slownik_zoe.c` — same tablice, silnik (`main/core/silnik.c`) nic o Zoe nie wie:
- **sygnały** (co czytamy z BMS): ramki okresowe `0x0F8` (HVIL, napięcie), `0x4DB` (ogniwa min/max)
  i odpowiedzi UDS `18DAF1DB` (SOC, SOH, temperatury, limity mocy, prąd) — dekodowane biernie,
  kto by nie pytał;
- **ramki wyjściowe** zestaw `AUTO` (`0x155` co 10 ms, `0x424/0x425/0x445` co 100 ms, układ z
  Battery-Emulator Gen1) i zestaw `BUDZENIE_BMS` (`373/375/376/0EE/5F8/6BF`, Battery-Emulator Gen2);
- **lista UDS** (`22 DD DD` do `18DADBF1`, prąd i SOC co drugie zapytanie).

Bajty oznaczone `STALA(0)` to miejsca do uzupełnienia z nagrań. Numeracja bitów jak w CanZE
(bit 0 = najstarszy bit bajtu 0). Zmiana słownika = edycja tablic → `idf.py build` → OTA.
Test każdej zmiany na nagraniu z auta, bez sprzętu:

```bash
make -C test odtworz && ./test/odtworz s00042.log [nasz.log]
```
Drukuje cień per ramka i bajt, ostatnie wartości sygnałów, nieznane ID; `nasz.log` zawiera
ramki `tx0`, które byśmy nadali (do SavvyCAN obok oryginału).

## Reguły bezpieczeństwa (parametry w `zoe.cfg`, zmienialne z WWW)

- Nadajemy tylko, gdy EVC budzi (`0x423` w ostatniej sekundzie); po zaniku nadawanie ustaje,
  bateria zasypia, akumulator 12 V nie jest ciągnięty.
- Limity mocy do auta = min(ZE50, `max_regen_kw`, `max_rozlad_kw`).
- BMS milczy dłużej niż `bms_cisza_ms` → stop nadawania do auta + alarm (EVC widzi to samo,
  co przy martwym LBC). Wznowienie po pierwszej ramce z BMS.
- Sygnał przeterminowany → ostatnia wartość zostaje, flaga na stronie; wartość spoza zakresu → ucięta.
- Znacznik „brak danych” z BMS (0F8 `FFFF`, 381 SOC `3FFF`/limit `3FF`, 382.B1 `FF`, 612 `7F`,
  4AE `FE×8`) kasuje od razu ostatnią wartość tej ramki (fw 0.4.0): zależna ramka do auta nie wychodzi
  do następnej ważnej, zamiast nieść starą wartość do końca ważności. Za krótka ramka nic nie kasuje.
- Ramka do auta, która już wychodziła, a jej źródło (np. 382/612/0F8) zamilkło przy żywym BMS dłużej
  niż 0,5 s → **alarm „wstrzymana”** (zdarzenie, ntfy najwyżej raz na minutę, 3 błyski, pole
  `wstrzymane` w `/api/stan`), zamiast cichej przerwy.
- Kolizja (obca ramka z naszym ID) → licznik, zdarzenie z danymi ramki najwyżej raz na sekundę na
  magistralę (z liczbą kolizji od poprzedniego wpisu — żadna nie ginie; surowe ramki są i tak w logu
  CAN), czerwona ciągła (najpewniej K1). W NASZ pełna obca ramka do auta jest kolizją także wtedy, gdy
  sami milczymy (`bez_nadawania = 1`): stary nadal dociera do auta, czyli K1 nie odciął. Ramki starego
  tłumacza na U2 w NASZ (373/UDS) też liczą się jako konflikt, każda jedna raz (obca `0x373` przy naszym
  budzeniu to „obcy tłumacz”, nie dodatkowo kolizja) — `konflikty`, `konflikt_ost`, `tlumaczy = konflikt`.
  Konflikty z ostatniej sekundy przed wyjściem z NASZ idą przy wyjściu tylko do logu (bez alarmu).
- Zmiana trybu tylko gdy auto śpi (KL15 wył. i cisza ≥ `cisza_s`); żądanie czeka (zielona
  mruga szybko). Wyjątki: start firmware z żądaniem NASZ wchodzi od razu; **bateria nie wstała**
  (w tym budzeniu minęło `alarm_s` od pierwszego `0x423` bez `0x0F8`) — wejście w NASZ od razu,
  bez czekania na sen (stary i tak nie działa). Wyjście z NASZ zawsze dopiero w śnie auta.
  Styk K2b musi potwierdzić w 200 ms, inaczej usterka i przelot. Pad ESP = przelot.

## Sterowanie: PUSZKA / AUTOMAT (fw 0.4.0)

`sterowanie` w cfg (pamiętane w ESP, zmieniane z telefonu przez `/api/ustaw` albo stroną cfg):
- **puszka** (domyślnie): tryb wybiera S1, jak dotąd (+ wyjątek „bateria nie wstała” wyżej).
- **automat**: S1 **ignorowany**. Każde budzenie zaczyna się w NAGRYWARCE (jedzie stary). Gdy bateria
  nie wstanie w `alarm_s` (domyślnie 3 s), puszka przełącza na NASZ i zostaje w nim do uśnięcia auta;
  następne budzenie znów daje szansę staremu. Usterka przekaźnika blokuje próbę do snu auta.
- Zmiana sterowania w trakcie jazdy nie przełącza trybu od razu — wyjście z NASZ czeka na sen.

## Kto tłumaczy (kontrolka w telefonie)

`/api/stan` → `tlumaczy`: `sen` (brak `0x423`), `konflikt` (NASZ i obca ramka < 2 s), `nasz` (NASZ i
nadajemy do auta), `stary` (ramka starego do auta < 1 s), `nikt`. Hipoteza do sprawdzenia: stary nic
nie nadaje, dopóki nie dostanie ramki od auta — przełącz na NASZ przy żywym starym i patrz na
`konflikty`, potem z powrotem NAGRYWARKA i sprawdź, czy stary dalej żyje.

## Sieć i dostęp

- **W domu**: klient Wi‑Fi (`wifi_ssid`, opcjonalnie druga sieć `wifi2_ssid` np. hotspot), stały
  adres `ip/maska/brama/dns` (puste `ip` = DHCP), nazwa `zoe.local` (mDNS).
- **Poza domem**: własny punkt dostępowy `ap_ssid` (domyślnie `Zoe-tlumacz`, hasło `ap_haslo`
  ≥ 8 znaków) pod `http://192.168.4.1/`. Włącza się po 30 s bez sieci domowej, gaśnie po jej
  połączeniu. **Przy włączonym zapłonie (KL15) AP działa zawsze**, także obok sieci domowej (APSTA) —
  telefon w aucie łączy się z `Zoe-tlumacz`.
- Radio gaśnie `wifi_po_usnieciu_min` (5) po uśnięciu auta, ale nie wcześniej niż
  `wifi_po_pobraniu_min` (10) po ostatnim pobieraniu (`/pobierz`, `/api/pliki`); budzi je KL15 albo
  pierwsza ramka CAN. `0` = zawsze włączone (~2 Ah/dobę).
- Pobieranie kawałkami (fw 0.4.0): `GET /pobierz?n=PLIK&od=BAJT&ile=BAJTY` (ile 1…4 MiB) oddaje
  dokładnie ten zakres, nagłówek `X-Rozmiar` = cały plik (migawka przy otwarciu); `od` > rozmiar → 416.
  Między kawałkami telefon pyta `/api/stan`, więc nagrywarka nie jest blokowana. Zgrywanie tylko po
  zaparkowaniu (telefon pilnuje `kl15`).
- `POST /api/ustaw?haslo=…&klucz=sterowanie|alarm_s&wartosc=…` — jedna linia cfg z telefonu
  (wersja +1, NVS + karta, działa od razu).

## Konfiguracja

Źródłem prawdy jest **NVS** (flash ESP) — puszka działa bez karty. `zoe.cfg` z karty jest
importowany przy starcie tylko, gdy NVS jest pusty albo `wersja =` w pliku jest większa.
Zapis przez WWW (pole tekstowe → „Zapisz”) podnosi wersję, zapisuje NVS i kopię na kartę.
Działa od razu: ntfy, `cisza_s`, `alarm_s`, `sterowanie`, `uds_bms`, `budz_bms`, `bez_nadawania`,
`bms_cisza_ms`, `max_*_kw`, `wifi_po_usnieciu_min`, `wifi_po_pobraniu_min`. Po restarcie: `wifi*`, `ip/...`, `ap_*`,
`bitrate_*`, `http_haslo`, `ntp`, `biurko`. Pierwsze `http_haslo` ustawia się z karty
(bez hasła strona nie pokazuje cfg). „Restart” i OTA tylko na uśpionym aucie.

**Po OTA z 0.3.0:** NVS ma stary tekst cfg z `alarm_s = 5` i bez `sterowanie` /
`wifi_po_pobraniu_min` (brakujące = domyślne: puszka, 10 min). Próg 3 s ustaw z telefonu (Tryb →
próg) albo w polu cfg: `alarm_s = 3`.

## Strona WWW (co 1 s)

Kto tłumaczy (NASZ/STARY/NIKT/KONFLIKT), tryb, sterowanie, próg, styki, sieć; **bateria na żywo** (każdy sygnał z wiekiem,
przeterminowany na czerwono); **tłumacz** (ramki/s, opóźnienie odbiór→nadanie śr./max,
kolizje, nieznane ID, diag `79B`, UDS); **cień** (zgodność całej ramki i każdego bajtu,
ostatnia para nasza/ich — od słownika v3 heartbeat w B6 `0x424`/B2 `0x445` też ma być ~100 %);
konfiguracja; pliki; zdarzenia; OTA.

## Format logu

Zgodny z `candump -l` (python-can `LogReader`, SavvyCAN). Kanały: `can0` = AUTO (odebrane),
`can1` = BMS (odebrane), `tx0` / `tx1` = nasze ramki nadane do auta / do BMS.

```
(12.345678) can1 0F8#FFFE6BEF00000000
(12.345912) tx0 155#7807F80057080000
```
Znacznik czasu = sekundy od startu ESP. `zdarzenia.txt`: `TRYB`, `NADAWANIE`, `KOLIZJA`,
`BMS milczy`, `PRZETERM`, `ZAKRES`, `NIEZNANE ID`, `STAT` (co minutę: tx, opóźnienia, cień, UDS).

## Kontrolki

| Zielona PRACA | znaczenie |
|---|---|
| błysk co 3 s | czuwa, sesja zamknięta |
| miga 2×/s | nagrywa |
| szybkie mruganie | żądanie S1 czeka, aż auto zaśnie |
| zgaszona | brak karty |

| Czerwona ALARM | znaczenie |
|---|---|
| 2 błyski co 2 s | karta: brak / błąd / mniej niż 200 MB wolnego |
| 3 błyski co 2 s | bateria nie wstała przy ostatnim budzeniu |
| świeci ciągle | usterka przekaźnika (nie potwierdził / puścił / przyklejony / załączony bez polecenia) |

Żółta NASZ jest wpięta sprzętowo w cewkę K1/K2.

## Piny (Waveshare ESP32-C6-DEV-KIT-N8, zmiana: `idf.py menuconfig` → Rejestrator Zoe)

| GPIO | funkcja | uwagi sprzętowe |
|---|---|---|
| 2 / 3 | CAN AUTO TX / RX → U1 D / R | **10k z TX do 3,3 V** (recesyw w trakcie startu ESP) |
| 10 / 11 | CAN BMS TX / RX → U2 D / R | **10k z TX do 3,3 V** |
| 5 | Rs obu SN65HVD230, **przez 1k** | wysoko = listen-only (nadajnik odcięty sprzętowo); nisko w NASZ i w trybie biurkowym |
| 18 / 19 / 20 / 21 | SD CS / SCK / MOSI / MISO | SPI 10 MHz |
| 0 | KL15 | **dzielnik 27k/10k + Zener 3,3 V + 100 nF** |
| 6 | S1 | zwarty do masy = NASZ; 10k do 3,3 V + 100 nF, 1k szeregowo |
| 4 | STAN (styk K2b) | zwarty do masy = przekaźnik załączony; 10k do 3,3 V + 100 nF |
| 1 | REL → baza BC337 przez 1k, 10k baza–masa | cewki K1+K2 |
| 22 / 23 | kontrolka zielona / czerwona | przez BC337, 1k w bazie |

Nie używać: GPIO8 (dioda RGB, strapping), 9 (BOOT), 12/13 (USB), 15 (strapping),
16/17 (konsola). GPIO4–7 to piny JTAG z możliwym podciąganiem przy resecie — tylko
wejścia i Rs, nigdy sterowanie przekaźnika.

## Projekt sprzętu — uwagi z przeglądu (16.11)

- **Zasilanie:** aku 12 V → bezpiecznik 1 A → 1N4007 → P6KE27A → 100 µF/50 V → Pololu D24V5F5 → 5 V.
- **Cewki K1+K2 (2× TQ2-12V, 23 mA) + żółta kontrolka:** jeden BC337, dioda 1N4148 na każdej cewce.
- **Ograniczenie:** STAN czyta styk K2, nie K1. Zacięty K1 w NASZ objawi się jako kolizja
  (obca ramka z naszym ID na stronie auta) — strona i zdarzenia to pokażą.
- **TQ2 pracuje do +70 °C otoczenia** — w NASZ cewki są pod prądem; zmierzyć temperaturę w puszce latem.
- **Pin 7 (KL15) jest w aucie za bezpiecznikiem 25 A** wspólnym z pompą; zmierzyć prąd na pinach
  1 i 7 przy budzeniu i ładowaniu; jeśli > 1 A, dołożyć bezpiecznik 3 A na pinie 7.
- **Antena pod maską:** stawiać anteną ku krawędzi nadkola. Poza domem łączyć się z AP przy aucie.
- **SN65HVD230 (3,3 V) na magistrali auta (5 V):** zakres −2…+7 V wystarcza; przy błędach
  magistrali bez powodu to pierwszy podejrzany.

## Montaż

Prototyp: **[MONTAZ.md](MONTAZ.md)** i instrukcje krokowe w `dok/`. PCB 90×70: gałąź `pcb`.

## Budowanie i wgrywanie

```bash
. ~/esp/esp-idf/export.sh          # ESP-IDF v6.1.1 (cyborg508); komponent mdns pobiera się sam
cd ~/zoe-logger && git switch tlumacz
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```
Bez ESP-IDF: `esptool --chip esp32c6 write-flash 0x0 wydanie/zoe-logger-pelny.bin`
(albo https://espressif.github.io/esptool-js/, adres 0x0). Kolejne wersje: strona →
Administracja → `wydanie/zoe-logger.bin` (OTA, tylko na uśpionym aucie).

## Karta i ustawienia

Karta FAT32 (High Endurance). Przy pierwszym starcie puszka zapisuje wzór `zoe.cfg`. Uzupełnij
`wifi_ssid/wifi_haslo`, `http_haslo`, `ap_haslo`, ntfy i **`wersja = 1`** — plik z karty wchodzi do
NVS, bo NVS jest pusty. Później edytuj z WWW; jeśli znów z karty, podnieś `wersja`.

## Test na biurku (CANable, `biurko = 1`, 120 Ω na obu końcach, H/L na oba transceivery)

```bash
sudo ip link set can0 up type can bitrate 500000
python3 tools/biurko_test.py ok | awaria | spoznione | obciazenie   # jak w 0.1.1 (NAGRYWARKA)
python3 tools/biurko_test.py bms      # S1 = NASZ, uds_bms = 1: udaje ZE50 + EVC, drukuje nasze 155/424/425/445
python3 tools/biurko_test.py evc      # samo 0x423 (test budzenia / NASZ bez nadawania)
```
Oczekiwane w `bms`: `155 7807F80057080000`, `424 000048B42C62552D` (B6 55/AA), `425 0000000002140109`,
`445 000055…/AA…`. Po przerwaniu `bms` → `ALARM BMS milczy`.

## Testy logiki (PC, bez ESP)

```bash
make -C test        # test_core (format, ring, sesja, strażnik, diody, cfg), test_silnik (słownik, bity, CRC8,
                    # ISO-TP, UDS, dekodowanie, składanie ramek, cień, kolizje), test_tryb (maszyna trybu)
```

## Kolejność w aucie (bez zmian na ślepo)

1. **NAGRYWARKA z cieniem** przez kilka jazd → poprawki słownika na PC z `odtworz`.
2. **NASZ bez nadawania** (`bez_nadawania = 1`) na postoju: czy stary tłumacz gada z BMS po
   odcięciu, czy bateria wstaje (decyzja o `budz_bms`).
3. **NASZ** na postoju: READY?
4. Wokół domu, pasażer na stronie (`Zoe-tlumacz` / `zoe.local`).

## Ograniczenia tej wersji

- Bez usypiania ESP (~40 mA bez Wi‑Fi, ~80 mA z Wi‑Fi); radio gaśnie po uśnięciu auta.
- Prąd pakietu z UDS odświeża się co ~0,5 s — za wolno na jazdę; pierwszy cel analizy nagrań:
  rozszyfrować `0x0F8` B4–6 (korelacja z `925D`).
- `0x381/0x382` (limity, SOC w ramkach okresowych ZE50) nierozszyfrowane — tylko w logu.
- Nie odpowiadamy na diagnostykę ph1 (`0x79B`) w imieniu baterii — liczymy zapytania.
- Bez podglądu ramek na żywo (GVRET) i bez parsera słownika z pliku (tablice w C).
