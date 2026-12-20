# CAN recordings – Zoe Ph1 with ZE50 pack, Nov–Dec 2026

Recorded by the box, xz-compressed candump format:

```
(timestamp_s) can0 ID#DATA
```

* `can0` = car-side CAN at the LV connector (pins 6/12): EVC and the old translator acting as a Ph1 LBC
  (or our firmware, in translator mode).
* `can1` = ZE50 BMS CAN (extra pair added by the conversion shop): BMS and the old translator.
* `tx0` / `tx1` = frames **our** firmware transmitted to the car / to the BMS (translator mode only).
* Timestamps are seconds since the ESP booted (not wall clock). 500 kbit/s, 11-bit IDs plus the 29-bit
  UDS pair `0x18DADBF1/0x18DAF1DB`.
* One file per wake-up session `sNNNNN[_YYYYMMDD-HHMM].log` (local time when the box had the time);
  long sessions are split into parts `_p2 … _pN` – concatenate them in order before replaying.
* Empty sessions (the car woke the box but nothing was written) are not included.

Decompress with `xz -dk *.xz`. Checksums of the compressed files: `SHA256SUMS` in each folder.

The SD card was wiped on 12 Dec 2026 and the box started numbering again from `s00001`, so the
recordings are in two folders:

* [`series-1/`](series-1/) – 21 Nov – 12 Dec 2026, fw 0.1.1–0.4.0: building the dictionary, the first
  in-car run of our translator, a full AC charge on the old translator.
* [`series-2/`](series-2/) – 13 – 20 Dec 2026, fw 0.4.0–0.6.0: **drives and AC charging (up to 100 %) on
  our translator**, plus drives on the old one for comparison.

Each folder has the box's event log `zdarzenia.txt` (boots, mode changes, Wi‑Fi, SD card, alarms, and from
fw 0.5.0 per-ID transmit statistics `TXID/TXBL/TXSTAT` and errors `TXERR` every minute); the home Wi‑Fi
name is replaced with `<home-wifi>`.

## Series 2 (13–20 Dec 2026)

“old” = recorder mode (`NAGRYWARKA`, the old translator talks to the car, our firmware only listens and
computes the shadow); “ours” = translator mode (`NASZ`, the old translator is cut off by relay K1, the box
talks to the car and wakes the BMS). The mode normally changes only while the car sleeps, so it is fixed for a
session. “drive” = more than a minute above 20 A discharge (max current from `0x0F8`).
Session numbers `s00035` and `s00036` occur twice (a numbering bug on SD remount, fixed in fw 0.6.0).

| File(s) | Start (local) | fw | Mode | Length (min:s) | What | Notes |
|---|---|---|---|---|---|---|
| `s00001_20261213-1254.log.xz` | 2026-12-13 12:54 | 0.4.0 | old | 3:36 | wake-up / standing |  |
| `s00002_20261213-1304.log.xz` (+2 parts) | 2026-12-13 13:04 | 0.4.0 | ours | 25:15 | drive, max 214 A | **First real drive on our translator with dictionary v3** (fw 0.4.0): 594 of our frames to the car were lost (no CAN retries) → fw 0.5.0. |
| `s00003_20261213-1332.log.xz` | 2026-12-13 13:32 | 0.4.0 | old | 3:00 | wake-up / standing |  |
| `s00004_20261213-1351.log.xz` | 2026-12-13 13:51 | 0.4.0 | old | 2:48 | wake-up / standing |  |
| `s00005_20261213-1512.log.xz` | 2026-12-13 15:12 | 0.4.0 | old | 3:17 | wake-up / standing |  |
| `s00006_20261213-1812.log.xz` | 2026-12-13 18:12 | 0.4.0 | old | 6:04 | wake-up / standing |  |
| `s00007_20261214-0211.log.xz` | 2026-12-14 02:11 | 0.4.0 | old | 0:44 | wake-up / standing |  |
| `s00008_20261214-1004.log.xz` | 2026-12-14 10:04 | 0.4.0 | old | 0:44 | wake-up / standing |  |
| `s00009_20261214-1502.log.xz` (+11 parts) | 2026-12-14 15:02 | 0.4.0 | old | 45:48 | drive, max 219 A | Old translator. The SD card was remounted 10× (12 parts) while the box was losing the home Wi‑Fi on departure. |
| `s00010_20261214-1605.log.xz` (+1 part) | 2026-12-14 16:05 | 0.4.0 | ours | 14:37 | drive, max 206 A | Drive on our translator (0.4.0); the range display blanked for 1–2 s a few times (lost frames). |
| `s00011_20261214-1630.log.xz` | 2026-12-14 16:30 | 0.4.0 | ours | 18:40 | drive, max 124 A | Drive on our translator (0.4.0). |
| `s00012_20261214-1654.log.xz` | 2026-12-14 16:54 | 0.4.0 | old | 2:53 | wake-up / standing |  |
| `s00013_20261215-0049.log.xz` | 2026-12-15 00:49 | 0.4.0 | old | 0:44 | wake-up / standing |  |
| `s00014_20261215-0842.log.xz` | 2026-12-15 08:42 | 0.4.0 | old | 0:44 | wake-up / standing |  |
| `s00015_20261215-1636.log.xz` | 2026-12-15 16:36 | 0.4.0 | old | 0:44 | wake-up / standing |  |
| `s00016_20261215-1807.log.xz` (+1 part) | 2026-12-15 18:07 | 0.4.0 | old | 7:19 | wake-up / standing |  |
| `s00017_20261216-0207.log.xz` | 2026-12-16 02:07 | 0.4.0 | old | 0:44 | wake-up / standing |  |
| `s00018_20261216-1000.log.xz` | 2026-12-16 10:00 | 0.4.0 | old | 0:45 | wake-up / standing |  |
| `s00019_20261216-1753.log.xz` | 2026-12-16 17:53 | 0.4.0 | old | 0:44 | wake-up / standing |  |
| `s00020_20261216-2004.log.xz` | 2026-12-16 20:04 | 0.4.0 | old | 2:50 | wake-up / standing |  |
| `s00021_20261216-2012.log.xz` (+2 parts) | 2026-12-16 20:12 | 0.5.0 | ours | 22:25 | drive, max 214 A | **Drive on fw 0.5.0** (CAN retries): 171 721 frames to the car, 550 retried, **0 lost**. 3 SD errors on departure. |
| `s00022_20261216-2109.log.xz` | 2026-12-16 21:09 | 0.5.0 | old | 2:51 | wake-up / standing |  |
| `s00023_20261217-0505.log.xz` | 2026-12-17 05:05 | 0.5.0 | old | 0:44 | wake-up / standing |  |
| `s00024_20261217-1258.log.xz` | 2026-12-17 12:58 | 0.5.0 | old | 0:45 | wake-up / standing |  |
| `s00025_20261217-1458.log.xz` | 2026-12-17 14:58 | 0.5.0 | old | 2:47 | wake-up / standing |  |
| `s00026_20261217-1507.log.xz` | 2026-12-17 15:07 | 0.5.0 | ours | 0:45 | wake-up / standing |  |
| `s00027_20261217-1508.log.xz` | 2026-12-17 15:08 | 0.5.0 | ours | 33:39 | AC charging, 30 min | **AC charging 11 kW on our translator**, 55 → 64 %. |
| `s00028_20261217-1542.log.xz` | 2026-12-17 15:42 | 0.5.0 | old | 9:10 | AC charging, 4 min | AC charging on the old translator (for comparison), same power. |
| `s00029_20261217-1552.log.xz` | 2026-12-17 15:52 | 0.5.0 | ours | 7:20 | AC charging, 5 min | AC charging on our translator, 72 %. |
| `s00030_20261217-1602.log.xz` | 2026-12-17 16:02 | 0.5.0 | ours | 4:08 | wake-up / standing | Cable unplugged; the car woke up and slept several times. |
| `s00031_20261217-1630.log.xz` | 2026-12-17 16:30 | 0.5.0 | ours | 2:35 | wake-up / standing |  |
| `s00032_20261217-1633.log.xz` | 2026-12-17 16:33 | 0.5.0 | ours | 5:37 | wake-up / standing |  |
| `s00033_20261217-1638.log.xz` (+6 parts) | 2026-12-17 16:38 | 0.5.0 | ours | 225:11 | AC charging, 119 min | **AC charging to 100 % on our translator** (3.7 h, 7 parts). At the end the car did **not** close the charging session (charger kept 490 W for 52 min, stopped by hand) → `0x424.B0` rule in fw 0.6.0. |
| `s00034_20261217-2139.log.xz` | 2026-12-17 21:39 | 0.5.0 | ours | 0:45 | wake-up / standing |  |
| `s00035_20261218-0532.log.xz` | 2026-12-18 05:32 | 0.5.0 | ours | 0:45 | wake-up / standing | Same session number twice (s00035, s00036): numbering bug on SD remount, fixed in 0.6.0. |
| `s00035_20261218-1325.log.xz` | 2026-12-18 13:25 | 0.5.0 | ours | 0:45 | wake-up / standing |  |
| `s00036_20261218-1522.log.xz` | 2026-12-18 15:22 | 0.5.0 | ours | 2:51 | wake-up / standing |  |
| `s00036_20261218-1539.log.xz` (+4 parts) | 2026-12-18 15:39 | 0.5.0 | old | 16:29 | drive, max 120 A |  |
| `s00037_20261218-1611.log.xz` | 2026-12-18 16:11 | 0.5.0 | ours | 15:22 | drive, max 147 A | Drive on our translator, started away from home Wi‑Fi: 0 SD errors. |
| `s00038_20261218-1632.log.xz` (+1 part) | 2026-12-18 16:32 | 0.5.0 | old | 13:45 | drive, max 153 A | Drive on the old translator. |
| `s00039_20261218-2002.log.xz` | 2026-12-18 20:02 | 0.5.0 | old | 15:05 | drive, max 113 A |  |
| `s00040_20261218-2027.log.xz` | 2026-12-18 20:27 | 0.5.0 | old | 14:44 | drive, max 118 A |  |
| `s00041_20261219-0031.log.xz` | 2026-12-19 00:31 | 0.5.0 | old | 0:44 | wake-up / standing |  |
| `s00042_20261219-0824.log.xz` | 2026-12-19 08:24 | 0.5.0 | old | 0:44 | wake-up / standing |  |
| `s00043_20261219-1027.log.xz` (+2 parts) | 2026-12-19 10:27 | 0.5.0 | old | 45:51 | drive, max 202 A | Drive on the old translator. |
| `s00044_20261219-1114.log.xz` | 2026-12-19 11:14 | 0.5.0 | old | 2:45 | wake-up / standing |  |
| `s00045_20261219-1411.log.xz` | 2026-12-19 14:11 | 0.5.0 | old | 30:23 | drive, max 203 A |  |
| `s00046_20261219-1503.log.xz` (+1 part) | 2026-12-19 15:03 | 0.5.0 | old | 41:48 | drive, max 202 A | Drive on the old translator. |
| `s00047_20261219-1914.log.xz` | 2026-12-19 19:14 | 0.5.0 | old | 2:43 | wake-up / standing |  |
| `s00048_20261220-0309.log.xz` | 2026-12-20 03:09 | 0.5.0 | old | 0:44 | wake-up / standing |  |
| `s00049_20261220-1009.log.xz` | 2026-12-20 10:09 | 0.6.0 | old | 8:09 | drive, max 149 A | Old translator. S1 switched to “ours” while driving; the box waits for the car to sleep (10:17:47). |
| `s00050_20261220-1018.log.xz` | 2026-12-20 10:18 | 0.6.0 | ours | 19:02 | drive, max 156 A | **First drive on fw 0.6.0** in translator mode (19 min): no alarms, 0 SD errors, 0 lost frames, Wi‑Fi released twice at −86/−90 dBm. |
| `s00051_20261220-1043.log.xz` | 2026-12-20 10:43 | 0.6.0 | ours | 4:43 | wake-up / standing | Fw 0.6.0, translator mode, standing after the drive. |

Short 44 s sessions are the car's own periodic wake-ups while parked.

## Series 1 (21 Nov – 12 Dec 2026)

All files below are in [`series-1/`](series-1/).

### Sessions with the old translator (used to build and check the dictionary)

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

### Other sessions

| File(s) | Date | What it is |
|---|---|---|
| `s00001.log.xz` … `s00005_20261205-0800.log.xz` | 21 Nov – 5 Dec | Desk tests and loop-back, early firmware. Not car traffic. |
| `s00018_20261210-2221.log.xz` | 10 Dec | Old translator **cut off** from the car (relay K1 energised). |
| `s00019_20261210-2252.log.xz` | 10 Dec | Car side only. |
| `s00021_20261210-2313.log.xz` | 10 Dec | **Our firmware (0.3.0, dictionary v2) in translator mode** in the car. The car would not go to sleep; the cause was `0x425.B0` (now mapped from `0x426.B1` in dictionary v3). |

`series-1/zdarzenia.txt` is the box's own event log (boots, mode changes, Wi-Fi, alarms) for the same period;
the home Wi-Fi name is replaced with `<home-wifi>`.
