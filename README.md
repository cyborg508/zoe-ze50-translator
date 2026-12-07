# Zoe Ph1 ↔ ZE50 CAN logger / translator

Open hardware + firmware for a **Renault Zoe Phase 1 converted to a ZE50 (52 kWh) battery pack**,
plus real CAN recordings from that car. (Polish README: [`README.pl.md`](README.pl.md).)

The conversion shop put a closed-source CAN translator inside the pack. It pretends to be a
Phase 1 LBC (battery ECU) towards the car and wakes the ZE50 BMS. Every now and then it fails to wake up,
and then the car won't start ("no communication with LBC"). This project lets us **understand
and, if needed, replace that translator without opening the pack**.

> ⚠️ Work in progress. The recorder works in the car. Translator mode (`NASZ`) has been
> written, unit-tested and replayed against real logs, but **has not been tested in the car yet**.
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
* Mode is selected with a switch on the dashboard (S1) and only changes while the car sleeps.
* Wi‑Fi web page: live status, shadow statistics, file download, config editor, OTA.

Hardware: ESP32‑C6 (Waveshare ESP32‑C6‑DEV‑KIT‑N8, two native TWAI controllers),
2× SN65HVD230 modules, microSD module, 2× Panasonic TQ2‑12V relays, Pololu D24V5F5 5 V regulator.
Prototype build notes (Polish) are in `MONTAZ.md` and `dok/`.
KiCad PCB (rev 1): [`pcb/`](pcb/). **Rev 1 has known errors (inverted relay pinout, KL15 divider),
see [`pcb/README.md`](pcb/README.md) before ordering.**

## What we learned from the recordings

All mappings below match the old translator in 99–100 % of frames across three sessions
(bits are MSB-first, bit 0 = B0 bit 7).

**ZE50 BMS (bus `can1`), broadcast by the BMS itself:**

| ID | Content |
|----|---------|
| `0x0F8` (10 ms) | B0–1 HVIL `FFFE`; B2–3 pack voltage /80 V; **current = (((B4 & 0x7F) << 8 \| B5) − 16000) / 32 A**, + = charging |
| `0x381` (100 ms) | **SOC = bits 39–51 × 0.01 %**; discharge power limit = bits 28–37 × 0.25 kW |
| `0x382` (100 ms) | B1 = regen / charge power limit × 0.5 kW (ramps 04→22 by itself after wake-up) |
| `0x4DB` | max / min cell voltage |
| `0x5A1…0x5F7`, `0x5DD` (3 s) | all 96 cell voltages, 12 bit each (≈ raw + 2000 mV) |
| `0x612` | probably B1 = Tmax + 40, B2 = Tmin + 40 °C |

**Old translator → car (bus `can0`), Phase 1 LBC frames:**

| ID | Content |
|----|---------|
| `0x155` (10 ms) | B0 = round(1.5 × `382`.B1); B1[3:0]:B2 = 2000 + floor(4 × I); B3 = `0x54`; B4–5 = 4 × SOC raw; B6–7 = U × 2 |
| `0x424` (100 ms) | `11 40` · regen = `382`.B1 · discharge = `381` limit / 2 · Tmin · SOH `0x66` (fixed 102 %) · heartbeat 55/AA · Tmax |
| `0x425` (100 ms) | fixed fake cell min/max (3750/3740 mV); B0/B1 not decoded yet |
| `0x445` (100 ms, DLC 7) | `80 55 [HB] 65 04 82 00` |
| `0x4AE` / `0x4AF` / `0x659` (~2.9 s) | copy of the BMS `0x4AE`, two constants |

**Old translator → BMS:** only `0x373` = `C1 40 [0x423.B4] [0x423.B6] 00 00 00 20`, i.e. it copies the
wake-up bytes (B2/5D) from the car's `0x423`. It does **not** send `0x375/0x376/0x0EE`.
On every wake-up it also sends UDS `10 03` + `14 FF FF FF` (clear all DTCs) to the BMS (`0x18DADBF1`).

**Healthy wake-up:** `0x423` from the EVC → `0x373` after 11 ms → first BMS frame after ~38 ms →
valid `0x155` to the car after ~1.9 s. On sleep: `0x423` B0 = 00 → BMS silent ~3 s later.

**Car:** `0x79B 02 21 04` (diagnostic request to the LBC) is sent twice at every state change and is
**never answered**, not even by the old translator.

Full byte-by-byte dictionary with sources and open questions (Polish): [`docs/tlumacz-v1.md`](docs/tlumacz-v1.md).

## Recordings

[`recordings/`](recordings/) holds three sessions from 6 Dec 2026 (wake-up, READY, battery heating,
AC charging, sleep, and two wake-ups in one session). See [`recordings/README.md`](recordings/README.md).
There is **no high-current driving** in them yet.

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
test/odtworz recordings/s00014_20261206-1910.log
```

Prebuilt images: `wydanie/zoe-logger.bin` (OTA) and `wydanie/zoe-logger-pelny.bin` (`esptool --chip esp32c6 write-flash 0x0 …`).
Analysis scripts used to decode the frames: `tools/analysis/` (Python 3, read the uncompressed logs).

## Status

* fw 0.3.0, dictionary v2. Replaying the three recordings, the frames match the old translator to the byte;
  the only differences are ±1 LSB in the current/SOC fields of `0x155` (sampling jitter).
* Reviewed in three rounds by an independent model (GPT); two known open issues for translator mode
  (stale value up to 1–2.5 s after the BMS withdraws it; no alarm when a single source frame disappears).
  They will be fixed before the first in-car test of `NASZ`.
* Next: record real driving (high current, regen) in recorder mode with the live shadow, then test
  translator mode on the drive, standing still first.

Code comments and most internal docs are in Polish. Questions and logs from other Zoe / ZE50
conversions are very welcome, especially a genuine Phase 1 41 kWh LBC log (`0x155/424/425/445`
and the `0x7BB` reply to `21 04`).

## License

MIT, see [`LICENSE`](LICENSE).
