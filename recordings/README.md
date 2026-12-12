# CAN recordings – Zoe Ph1 with ZE50 pack, Nov–Dec 2026

Recorded by the box, xz-compressed candump format:

```
(timestamp_s) can0 ID#DATA
```

* `can0` = car-side CAN at the LV connector (pins 6/12): EVC and the old translator acting as a Ph1 LBC
  (or our firmware, in translator mode).
* `can1` = ZE50 BMS CAN (extra pair added by the conversion shop): BMS and the old translator.
* Timestamps are seconds since the ESP booted (not wall clock). 500 kbit/s, 11-bit IDs plus the 29-bit
  UDS pair `0x18DADBF1/0x18DAF1DB`.
* One file per wake-up session `sNNNNN[_YYYYMMDD-HHMM].log` (date in UTC when the box had the time);
  long sessions are split into parts `_p2 … _p9` – concatenate them in order before replaying.
* Empty sessions (s00006–s00012, s00016: the car woke the box but nothing was written) are not included.

Decompress with `xz -dk *.xz`. Checksums of the compressed files: `SHA256SUMS`.

## Sessions with the old translator (used to build and check the dictionary)

| File(s) | Date | Time span (s) | What happens |
|---|---|---|---|
| `s00013.log.xz` | 6 Dec | 0–296 | First recording of both buses. Wake-up (first ~0.5 s missing), READY 47.5–161 s, sleep at ~293 s. Only creeping, max −4 A. |
| `s00014_20261206-1910.log.xz` | 6 Dec | 491–1053 | Wake-up, READY 504–545 s, battery heating 615–700 s (up to −8.5 A ≈ 3 kW), AC charging 702–925 s, SOC 55.4→56.2 %, sleep at 1050 s. |
| `s00015_20261206-2003.log.xz` | 6 Dec | 3655–3954 | Charge flap opened with the key fob → cold wake-up, car asleep at 3667.5 s, second ("warm") wake-up at 3693 s → AC charging at +24 A, sleep at 3953 s. On the warm wake-up the old translator answers in 1 ms and skips its start-up sequence. |
| `s00017.log.xz` | 10 Dec | 0–502 | Several short wake-ups. |
| `s00020_20261210-2258.log.xz` | 10 Dec | 365–1222 | Standing, READY. |
| `s00022.log.xz` | 10 Dec | 0–247 | Standing. |
| `s00023.log.xz` | 11 Dec | 0–486 | Wake-up where the BMS starts **12 s late**. |
| `s00024_20261211-2247*.log.xz` (9 parts) | 11–12 Dec | 786–13279 | **AC charging to 100 % (~5 h).** SOC crosses 81.92 % (bit 38 of `0x381` – the reason SOC is 14 bits wide) and reaches the end of charge. At t ≈ 900 s the BMS starts 114 s late. |
| `s00025_20261212-0442.log.xz` | 12 Dec | 22056–22205 | Standing after the charge (SOC ~100 %). |
| `s00026_20261212-0629.log.xz` | 12 Dec | 28522–28669 | Standing. |
| `s00027_20261212-0916*.log.xz` (3 parts) | 12 Dec | 38505–43832 | **Driving** (real traction current and regen) and going to sleep. |
| `s00028_20261212-1101.log.xz` | 12 Dec | 44844–45221 | Going to sleep, wake-ups. |

Results of replaying all of them through dictionary v2 and v3: [`../docs/slownik-v3-odtworzenie.md`](../docs/slownik-v3-odtworzenie.md)
(Polish). Dictionary v3 differs from the old translator in 0.86 % of the frames, almost all of it
±1 LSB of current/voltage in `0x155`, caused by the old translator sometimes sampling a 10 ms older `0x0F8`.

## Other sessions

| File(s) | Date | What it is |
|---|---|---|
| `s00001.log.xz` … `s00005_20261205-0800.log.xz` | 21 Nov – 5 Dec | Desk tests and loop-back, early firmware. Not car traffic. |
| `s00018_20261210-2221.log.xz` | 10 Dec | Old translator **cut off** from the car (relay K1 energised). |
| `s00019_20261210-2252.log.xz` | 10 Dec | Car side only. |
| `s00021_20261210-2313.log.xz` | 10 Dec | **Our firmware (0.3.0, dictionary v2) in translator mode** in the car. The car would not go to sleep; the cause was `0x425.B0` (now mapped from `0x426.B1` in dictionary v3). |

`zdarzenia.txt` is the box's own event log (boots, mode changes, Wi-Fi, alarms) for the same period;
the home Wi-Fi name is replaced with `<home-wifi>`.
