# Zoe Ph1 ↔ ZE50 CAN logger / translator

Open hardware + firmware for a **Renault Zoe Phase 1 converted to a ZE50 (52 kWh) battery pack**,
plus real CAN recordings from that car. (Polish README: [`README.pl.md`](README.pl.md).)

The conversion shop put a closed-source CAN translator inside the pack. It pretends to be a
Phase 1 LBC (battery ECU) towards the car and wakes the ZE50 BMS. Every now and then it fails to wake up,
and then the car won't start ("no communication with LBC"). This project lets us **understand
and, if needed, replace that translator without opening the pack**.

> ⚠️ Work in progress. The recorder works in the car. Translator mode (`NASZ`) is unit-tested and
> replayed against ~5 h of real logs (charging and driving). One short in-car test with fw 0.3.0
> (10 Dec 2026) showed one wrong frame (`0x425.B0`, the car would not go to sleep); that is fixed in
> dictionary v3 / **fw 0.4.0, which has not been tested in the car yet**.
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

### HTTP API (fw 0.4.0)

* `GET /api/stan` – JSON status: mode, `sterowanie`, `tlumaczy`, `konflikty`, `konflikt_ost`,
  `wstrzymane[]`, `alarm_s`, `bateria_milczy`, decoded signals, card, Wi‑Fi.
* `POST /api/ustaw?haslo=…&klucz=sterowanie|alarm_s&wartosc=…` – change one setting (password protected).
* `GET /api/pliki`, `GET /pobierz?n=FILE[&od=OFFSET&ile=BYTES]` – list / download recordings, also in
  ranges (header `X-Rozmiar` = full file size), so a phone can fetch them in chunks and resume.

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
| `0x424` (100 ms) | `11 40` · regen = `382`.B1 · discharge = `381` limit / 2 · Tmin · SOH `0x66` (fixed 102 %) · **B6 = heartbeat** · Tmax |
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
valid `0x155` to the car after ~1.9 s. On sleep: `0x423` B0 = 00 → BMS silent ~3 s later.
Sometimes the BMS starts late (12 s and 114 s seen in the recordings).

**Car:** `0x79B 02 21 04` (diagnostic request to the LBC) is sent twice at every state change and is
**never answered**, not even by the old translator.

Full byte-by-byte dictionary with sources and open questions (Polish): [`docs/tlumacz-v1.md`](docs/tlumacz-v1.md);
replay results of dictionary v2 vs v3 on every recording: [`docs/slownik-v3-odtworzenie.md`](docs/slownik-v3-odtworzenie.md).

## Recordings

[`recordings/`](recordings/) holds every non-empty session from 21 Nov to 12 Dec 2026: wake-ups,
READY, battery heating, AC charging up to 100 % (5 h), a drive with real traction current and regen,
the first in-car run of our translator, and the box's event log. See [`recordings/README.md`](recordings/README.md).

## Building and testing

```sh
# firmware (ESP-IDF v6.1)
idf.py build                               # OTA image: build/zoe-logger.bin
idf.py merge-bin -o zoe-logger-pelny.bin   # full flash image for 0x0

# PC unit tests (no ESP-IDF needed)
make -C test

# replay a recording through the translator engine and compare with the old translator ("shadow")
make -C test odtworz
xz -dk recordings/*.xz
cat recordings/s00027_20261212-0916*.log | test/odtworz /dev/stdin
# ODTWORZ_NASZ=1 simulates translator mode, ODTWORZ_PRZYKLADY=N prints the first N mismatches per frame
```

Prebuilt images:
* `wydanie/kandydat-0.4.0/zoe-logger.bin` – **fw 0.4.0 candidate** (OTA image, not yet tested in the car).
  After the OTA set `alarm_s = 3` (the config keeps the old value 5).
* `wydanie/zoe-logger.bin` (OTA) and `wydanie/zoe-logger-pelny.bin` (`esptool --chip esp32c6 write-flash 0x0 …`) – fw 0.3.0.

Analysis scripts used to decode the frames: `tools/analysis/` (Python 3, read the uncompressed logs).

## Status

* **fw 0.4.0 (candidate), dictionary v3.** Replaying all 12 sessions with the old translator: 0.86 % of
  frames differ, ~98 % of that is ±1 LSB of current/voltage in `0x155` (sampling a 10 ms older `0x0F8`);
  `0x425` 0.003 %, `0x424` 0.12 %, `0x445` 0.05 %, `0x4AE/4AF/659` 0 %. Dictionary v2 (fw 0.3.0) was 58 %.
* New in 0.4.0: `sterowanie` PUSZKA/AUTOMAT, immediate switch when the battery did not wake,
  "who is translating" indicator, every conflict logged, held-back frames alarm, `/api/ustaw`,
  range downloads, AP while the ignition is on, Wi‑Fi off 10 min after the last download.
* Reviewed by an independent model (GPT) until it passed (7 rounds); PC tests and ESP-IDF build pass.
* Next: in-car test of fw 0.4.0 – recorder mode with the live shadow first, then `NASZ` standing still.

Code comments and most internal docs are in Polish. Questions and logs from other Zoe / ZE50
conversions are very welcome, especially a genuine Phase 1 41 kWh LBC log (`0x155/424/425/445`
and the `0x7BB` reply to `21 04`).

## License

MIT, see [`LICENSE`](LICENSE).
