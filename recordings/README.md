# CAN recordings – Zoe Ph1 with ZE50 pack, 6 Dec 2026

Recorded by the box in recorder mode (both transceivers listen-only), xz-compressed candump format:

```
(timestamp_s) can0 ID#DATA
```

* `can0` = car-side CAN at the LV connector (pins 6/12): EVC and the old translator acting as a Ph1 LBC.
* `can1` = ZE50 BMS CAN (extra pair added by the conversion shop): BMS and the old translator.
* Timestamps are seconds since the ESP booted (not wall clock). 500 kbit/s, 11-bit IDs plus the 29-bit UDS pair `0x18DADBF1/0x18DAF1DB`.
* Outside temperature ~0–5 °C, battery 0–1 °C, SOC 55–59 %.

| File | Time span (s) | What happens |
|------|---------------|--------------|
| `s00013.log.xz` | 0–296 | Wake-up (first ~0.5 s missing), READY 47.5–161 s, shut-down, sleep at ~293 s. Only creeping, max −4 A. |
| `s00014_20261206-1910.log.xz` | 491–1053 | Complete wake-up at 490.81 s, READY 504–545 s, battery heating 615–700 s (up to −8.5 A ≈ 3 kW), AC charging 702–925 s (+16 A, then +23 A), SOC 55.4→56.2 %, sleep at 1050 s. |
| `s00015_20261206-2003.log.xz` | 3655–3954 | Charge flap opened with the key fob → cold wake-up at 3655 s, car falls asleep at 3667.5 s, 23 s of silence, second wake-up at 3693 s (cable plugged in) → AC charging at +24 A without heating, SOC 57.6→58.6 %, sleep at 3953 s. The second ("warm") wake-up looks different: the old translator answers in 1 ms and skips its start-up sequence. |

Decompress with `xz -dk *.xz`. Checksums: `SHA256SUMS`.
