# Zoe Ph1 ↔ ZE50 CAN logger / translator

Open hardware + firmware for a **Renault Zoe Phase 1 converted to a ZE50 (52 kWh) battery pack**,
plus real CAN recordings from that car. (Polish README: [`README.pl.md`](README.pl.md).)

The conversion shop put a closed-source CAN translator inside the pack. It pretends to be a
Phase 1 LBC (battery ECU) towards the car and wakes the ZE50 BMS. Every now and then it fails to wake up,
and then the car won't start ("no communication with LBC"). This project lets us **understand
and, if needed, replace that translator without opening the pack**.

> ⚠️ Work in progress. The recorder works in the car. **Translator mode (`NASZ`) has been driven and
> AC-charged in the car** (13–20 Dec 2026, fw 0.4.0–0.6.0), including a charge to 100 %. With fw 0.5.0
> the car did not close the charging session at 100 %; the fix (`0x424.B0`) is in **fw 0.6.0, installed
> 20 Dec 2026 – driven, not yet charged to 100 %**.
> High-voltage vehicle, safety-relevant bus: use at your own risk.

## How it works

A small box sits on the pack's 12-pin LV connector (Yazaki 7282/7283), on an extension harness
between the car harness and the pack:

```
car harness ──► [ box ] ──► pack (ZE50 BMS + old translator)
                 │  U1 = car CAN (pins 6/12, car side of relay K1)
                 │  U2 = ZE50 BMS CAN (extra pair added by the conversion shop)
                 │  K1 = DPDT relay: de-energised = stock pass-through of 6/12,
                 │       energised = cuts the old translator off from the car
                 │  K2 = adds 120 Ω termination on the car side
```

* **Recorder mode (`NAGRYWARKA`)**: both transceivers listen-only (hardware Rs pin), every frame goes
  to a candump-style log on microSD (`can0` = car, `can1` = BMS), one file per wake-up session.
  A "shadow" engine computes what *our* translator would send and compares it byte by byte
  with the old translator, live.
* **Translator mode (`NASZ`)**: K1 cuts the old translator off from the car; the box sends
  the Phase 1 LBC frames to the car and wakes the ZE50 BMS itself over the extra pair.
  If the ESP dies, K1 drops out and the car is back on the stock path.
* **Who selects the mode** (`sterowanie`, stored in the ESP, fw 0.4.0):
  * `puszka` (default): the dashboard switch S1. The mode changes only while the car sleeps, except
    when the battery did not wake up (`alarm_s`, default 3 s after the car's first `0x423` with no
    `0x0F8` from the BMS) – then S1 = `NASZ` takes effect immediately.
  * `automat`: S1 is ignored. Every wake-up starts on the old translator; if the battery does not
    wake within `alarm_s`, the box switches to `NASZ` by itself and stays there until the car sleeps.
* **Conflict detection**: a foreign frame with our ID while we transmit (or any full foreign frame to
  the car while in `NASZ`, even when we are silent), and old-translator `0x373`/UDS on the BMS bus in
  `NASZ`, are counted, logged (at most once per second per bus, with a counter) and raise a
  continuous red LED + ntfy alert. Frames whose BMS source disappears while the BMS is alive are
  **held back** (not sent stale) with a separate alarm.
* Wi‑Fi web page: live status, "who is translating now" (`sen / nikt / stary / nasz / konflikt`),
  shadow statistics, file download, config editor, OTA. Own access point while the ignition is on;
  the radio switches off 10 min after the last download once the car sleeps.

Hardware: ESP32‑C6 (Waveshare ESP32‑C6‑DEV‑KIT‑N8, two native TWAI controllers),
2× SN65HVD230 modules, microSD module, 2× Panasonic TQ2‑12V relays, Pololu D24V5F5 5 V regulator.
Prototype build notes (Polish) are in `MONTAZ.md` and `dok/`.
KiCad PCB (rev 1): [`pcb/`](pcb/). **Rev 1 has known errors (inverted relay pinout, KL15 divider),
see [`pcb/README.md`](pcb/README.md) before ordering.**

### HTTP API (fw 0.4.0+)

* `GET /api/stan` – JSON status: mode, `sterowanie`, `tlumaczy`, `konflikty`, `konflikt_ost`,
  `wstrzymane[]`, `alarm_s`, `bateria_milczy`, decoded signals, card, Wi‑Fi.
* `POST /api/ustaw?haslo=…&klucz=sterowanie|alarm_s&wartosc=…` – change one setting (password protected).
* `GET /api/pliki`, `GET /pobierz?n=FILE[&od=OFFSET&ile=BYTES]` – list / download recordings, also in
  ranges (header `X-Rozmiar` = full file size), so a phone can fetch them in chunks and resume.
* fw 0.5.0+: `/api/stan` also has per-bus transmit counters (`tx_ok/tx_fail/tx_pon/tx_restart/tx_anul`) and SD
  card counters (`sd_bledy`, `sd_remonty`, `sd_dziura_max_ms`; fw 0.6.0 `sd_ponowienia` = [recovered, attempts]).

## What we learned from the recordings

All mappings below match the old translator in > 99 % of frames over ~2.8 million compared frames
from 12 sessions, including a full charge to 100 % and a drive (bits are MSB-first, bit 0 = B0 bit 7).

**ZE50 BMS (bus `can1`), broadcast by the BMS itself:**

| ID | Content |
|----|---------|
| `0x0F8` (10 ms) | B0–1 HVIL `FFFE`; B2–3 pack voltage /80 V; **current = (((B4 & 0x7F) << 8 \| B5) − 16000) / 32 A**, + = charging |
| `0x381` (100 ms) | **SOC = bits 38–51 (14 bit) × 0.01 %**, `0x3FFF` = not available; energy = bits 52–60 × 0.1 kWh; discharge power limit = bits 28–37 × 0.25 kW |
| `0x382` (100 ms) | B1 = regen / charge power limit × 0.5 kW (ramps 04→22 by itself after wake-up) |
| `0x4DB` | max / min cell voltage |
| `0x5A1…0x5F7`, `0x5DD` (3 s) | all 96 cell voltages, 12 bit each (≈ raw + 2000 mV) |
| `0x612` | B1 = Tmax + 40, B2 = Tmin + 40 °C (used in `0x424`) |
| `0x4AE` | `FE × 8` right after wake-up = no data (the old translator never forwards it) |

`FF`/`7F` "not available" markers are treated as missing data: the value is dropped at once, never
forwarded.

**Old translator → car (bus `can0`), Phase 1 LBC frames:**

| ID | Content |
|----|---------|
| `0x155` (10 ms) | B0 = round(1.5 × `382`.B1); B1[3:0]:B2 = 2000 + floor(4 × I); B3 = `0x54`; B4–5 = 4 × SOC raw; B6–7 = U × 2 |
| `0x424` (100 ms) | B0 = `11`, or **`12` while the BMS charge limit `382`.B1 = 0 and the car is charging (`426`.B1 & E0 = A0) – this is how the car learns that the charge is finished** · `40` · regen = `382`.B1 · discharge = `381` limit / 2 · Tmin · SOH `0x66` (fixed 102 %) · **B6 = heartbeat** · Tmax |
| `0x425` (100 ms) | B0[7:1] = map of `0x426`.B1 & E0 (`00→24, 60→2A, A0→0A`); B0[0]:B1 = energy from `0x381` bits 52–60 (`1FE` before the first valid `0x381`); fixed fake cell min/max (3750/3740 mV) |
| `0x445` (100 ms, DLC 7) | `80 55 [HB] 65 04 82 00` |
| `0x4AE` / `0x4AF` / `0x659` (~2.9 s) | copy of the BMS `0x4AE`, two constants |

**Heartbeat** (`0x424`.B6 = `0x445`.B2) is not a clock: it answers the car's challenge in `0x423`.B4
(`5D → 55`, `B2 → AA`).

**Old translator → BMS:** only `0x373` = `C1 40 [0x423.B4] [0x423.B6] 00 00 00 20`, i.e. it copies the
wake-up bytes (B2/5D) from the car's `0x423`. It does **not** send `0x375/0x376/0x0EE`.
On every wake-up it also sends UDS `10 03` + `14 FF FF FF` (clear all DTCs) to the BMS (`0x18DADBF1`).
While the BMS is still silent after a wake-up, it sends filler `0x155 = FF CF FF 54 FF F8 0C CC`
(our firmware sends nothing instead and wakes the BMS itself).

**Healthy wake-up:** `0x423` from the EVC → `0x373` after 11 ms → first BMS frame after ~38 ms →
valid `0x155` to the car after ~1.9 s. Before that the old translator sends `0x155` with "not available"
markers, and it starts `0x424/0x425/0x445` in the same millisecond (and `0x4AE/0x4AF/0x659` together).
Our firmware did `0x445` first until 0.5.0; the EVC noticed (its heartbeat `0x423`.B4 ≠ B6 for 0.4–2.9 s
at every start). fw 0.6.0 starts the frames the same way as the old translator. On sleep: `0x423` B0 = 00 → BMS silent ~3 s later.
Sometimes the BMS starts late (12 s and 114 s seen in the recordings).

**Car:** `0x79B 02 21 04` (diagnostic request to the LBC) is sent twice at every state change and is
**never answered**, not even by the old translator.

Full byte-by-byte dictionary with sources and open questions (Polish): [`docs/tlumacz-v1.md`](docs/tlumacz-v1.md);
replay results of dictionary v2 vs v3 on every recording: [`docs/slownik-v3-odtworzenie.md`](docs/slownik-v3-odtworzenie.md).

## Recordings

[`recordings/`](recordings/) holds every non-empty session from 21 Nov to 20 Dec 2026 (~200 MB xz):
* [`series-1/`](recordings/series-1/) (21 Nov – 12 Dec): wake-ups, READY, battery heating, AC charging up to
  100 % (5 h) and a drive on the old translator, the first in-car run of our translator;
* [`series-2/`](recordings/series-2/) (13 – 20 Dec): **drives and AC charging (including to 100 %) on our
  translator** with fw 0.4.0, 0.5.0 and 0.6.0 (the log contains our transmitted frames as `tx0`/`tx1`),
  plus drives on the old translator.

Each series has the box's event log. Per-session table: [`recordings/README.md`](recordings/README.md).

## Building and testing

```sh
# firmware (ESP-IDF v6.1)
idf.py build                               # OTA image: build/zoe-logger.bin
idf.py merge-bin -o zoe-logger-pelny.bin   # full flash image for 0x0

# PC unit tests (no ESP-IDF needed)
make -C test

# replay a recording through the translator engine and compare with the old translator ("shadow")
make -C test odtworz
xz -dk recordings/series-1/*.xz
cat recordings/series-1/s00027_20261212-0916*.log | test/odtworz /dev/stdin
# ODTWORZ_NASZ=1 simulates translator mode, ODTWORZ_PRZYKLADY=N prints the first N mismatches per frame
```

Prebuilt images:
* `wydanie/kandydat-0.6.0/zoe-logger.bin` – **fw 0.6.0** (OTA image, in the car since 20 Dec 2026).
  Also on the [releases page](https://github.com/cyborg508/zoe-ze50-translator/releases) as `v0.6.0-rc`.
* `wydanie/kandydat-0.5.0/`, `wydanie/kandydat-0.4.0/` – previous versions (0.5.0 is the rollback image).
  After an OTA from 0.3.0 set `alarm_s = 3` (the config keeps the old value 5).
* The `kandydat-*` images are built from a clean `git archive` of the tagged source.
* `wydanie/zoe-logger.bin` (OTA) and `wydanie/zoe-logger-pelny.bin` (`esptool --chip esp32c6 write-flash 0x0 …`) – fw 0.3.0.

Analysis scripts used to decode the frames: `tools/analysis/` (Python 3, read the uncompressed logs).

## Status (20 Dec 2026)

* **fw 0.6.0, dictionary v3.1 – in the car.** First drive in translator mode (19 min, session `s00050`):
  no alarms, no SD errors, no lost frames. Replaying every recording with the old translator: after the
  start-up phase 0.895 % of frames differ (almost all ±1 LSB of current/voltage in `0x155`, from sampling a
  10 ms older `0x0F8`); end of charge (`0x424.B0`) 0 differences; during start-up ~11× fewer frames (637 vs 7291) where we would
  stay silent and the old translator already sends.
* **History**
  * 0.6.0 (19 Dec): `0x424.B0 = 12` at the end of charge; start-up like the old translator (`0x155` with
    "not available" markers at once, `0x424/425/445` together, start-up phase at most 5 s after the BMS is alive,
    then a missing source raises an alarm); SD card: retry a failed write/open twice before remounting, SPI
    10 → 4 MHz; Wi‑Fi: with the ignition on and a weak home network (< −80 dBm for 3 s) the box drops it and keeps
    only its own AP (fighting for the vanishing home Wi‑Fi on departure coincided with SD card errors);
    session number kept in NVS (an empty card no longer restarts numbering).
  * 0.5.0 (16 Dec): CAN transmit retries (fw 0.4.0 dropped ~0.3 % of its frames to the car on bus errors; in
    those drives the range display briefly blanked a few times) with a watchdog (frame stuck > 200 ms → controller restart); per-ID
    transmit statistics and error types in the event log; SD errors kept in RAM until the card is back.
  * 0.4.0 (12 Dec): dictionary v3, `sterowanie` PUSZKA/AUTOMAT, immediate switch when the battery did not wake,
    "who is translating" indicator, conflict logging, held-back frames alarm, `/api/ustaw`, range downloads,
    AP while the ignition is on.
* In-car so far: translator mode driven on 0.4.0/0.5.0/0.6.0, AC charging 11 kW on 0.5.0 including to 100 %
  (same power and behaviour as the old translator, except the end of charge – fixed in 0.6.0).
* Every version reviewed by an independent model (GPT); PC tests and ESP-IDF build pass. For 0.6.0 the last
  review round still had findings that we judged not to affect the frames sent to the car.
* Next: charge to 100 % on 0.6.0 (does the car close the session by itself?).

Code comments and most internal docs are in Polish. Questions and logs from other Zoe / ZE50
conversions are very welcome, especially a genuine Phase 1 41 kWh LBC log (`0x155/424/425/445`
and the `0x7BB` reply to `21 04`).

## License

MIT, see [`LICENSE`](LICENSE).
