#!/usr/bin/env python3
"""Test rejestratora na biurku z CANable (candleLight, SocketCAN).

Okablowanie: CANable H/L -> H/L obu transceiverów (U1 i U2 na tej samej parze),
120 Ω na obu końcach (zworka w CANable + rezystor przy rejestratorze).
W zoe.cfg: biurko = 1 (strona AUTO potwierdza ramki, inaczej CANable nie dostanie ACK).

    sudo ip link set can0 up type can bitrate 500000
    python3 biurko_test.py ok          # budzenie udane   -> BUDZENIE OK lbc~800ms ...
    python3 biurko_test.py awaria      # LBC milczy       -> ALARM po alarm_s, 3 błyski czerwonej
    python3 biurko_test.py spoznione   # LBC po 8 s       -> ALARM, potem BUDZENIE spoznione
    python3 biurko_test.py obciazenie  # 2000 ramek/s przez 20 s z licznikiem w danych
    python3 biurko_test.py sprawdz s00007.log   # szuka dziur w liczniku z testu obciążenia
    python3 biurko_test.py bms [s]     # udaje ZE50 + EVC (0F8/4DB/423 + odpowiedzi UDS); drukuje nasze 155/424/425/445
    python3 biurko_test.py evc [s]     # samo 0x423 co 100 ms (test "NASZ bez nadawania", budzenie)

Wynik: strona rejestratora albo /sd/zdarzenia.txt.
"""
import sys
import time

FLOOD_ID = 0x700
WAKE_423 = [0x07, 0x1E, 0x00, 0x05, 0xB2, 0xA0, 0xB2, 0xBF]  # z nasłuchu 08.11


def bus():
    import can
    return can.Bus(interface="socketcan", channel="can0")


def msg(arb_id, data):
    import can
    return can.Message(arbitration_id=arb_id, data=bytes(data), is_extended_id=False)


def periodic(b, arb_id, data, period_s):
    return b.send_periodic(msg(arb_id, data), period_s)


def scenario(lbc_after_s, duration_s=12.0):
    """Auto budzi przez duration_s. lbc_after_s=None -> LBC milczy."""
    b = bus()
    tasks = [periodic(b, 0x423, WAKE_423, 0.1)]
    t0 = time.monotonic()
    started = set()
    plan = [(0.6, "tlumacz", [(0x373, 0.1), (0x375, 0.1), (0x376, 0.1), (0x0EE, 0.1)])]
    if lbc_after_s is not None:
        plan.append((lbc_after_s, "lbc", [(0x0F8, 0.025)]))
        plan.append((lbc_after_s + 0.1, "bateria_auto", [(0x155, 0.01), (0x424, 0.1)]))
    while (el := time.monotonic() - t0) < duration_s:
        for at, name, frames in plan:
            if el >= at and name not in started:
                started.add(name)
                print(f"{el:5.2f} s  start: {name}")
                tasks += [periodic(b, i, [0x11] * 8, p) for i, p in frames]
        time.sleep(0.01)
    for t in tasks:
        t.stop()
    b.shutdown()
    print("koniec budzenia; sesja zamknie się po cisza_s sekundach")


def flood(rate=2000, seconds=20):
    import can
    b = bus()
    period = 1.0 / rate
    n = 0
    t0 = time.monotonic()
    while time.monotonic() - t0 < seconds:
        data = n.to_bytes(4, "little") + b"\xAA\x55\xAA\x55"
        try:
            b.send(msg(FLOOD_ID, data), timeout=0.2)
            n += 1
        except can.CanError:
            time.sleep(0.001)
            continue
        wait = t0 + n * period - time.monotonic()
        if wait > 0:
            time.sleep(wait)
    b.shutdown()
    print(f"wysłane {n} ramek 0x{FLOOD_ID:03X} w {seconds} s")


def check(path):
    last, gaps, count = {}, {}, {}
    with open(path) as f:
        for line in f:
            parts = line.split()
            if len(parts) != 3 or "#" not in parts[2]:
                continue
            arb, data = parts[2].split("#", 1)
            if int(arb, 16) != FLOOD_ID or len(data) < 8:
                continue
            ch = parts[1]
            seq = int.from_bytes(bytes.fromhex(data[:8]), "little")
            count[ch] = count.get(ch, 0) + 1
            if ch in last and seq != last[ch] + 1:
                gaps[ch] = gaps.get(ch, 0) + (seq - last[ch] - 1)
            last[ch] = seq
    for ch in sorted(count):
        print(f"{ch}: {count[ch]} ramek, brakujących w ciągu: {gaps.get(ch, 0)}")
    if not count:
        print("brak ramek testu obciążenia w pliku")


def bms(seconds=60.0):
    """Udaje ZE50 i EVC na jednej parze: 0F8 co 25 ms, 4DB co 100 ms, 423 co 100 ms + odpowiedzi UDS
    (SOC 55,7 %, 10 A, lad./regen 36 kW, rozlad. 96 kW, t 4/5 C, SOH 98 %). Wymaga S1 = NASZ i biurko = 1.
    Oczekiwane: 155 7807F80057080000, 424 000048B42C62552D (B6 55/AA), 425 0000000002140109, 445 000055/AA00...
    Po Ctrl-C (koniec 0F8) rejestrator zglasza 'ALARM BMS milczy'."""
    import can
    b = bus()
    odp = {0x9001: b"\x16\xEE", 0x925D: b"\x80\xC0", 0x9003: b"\x26\x48", 0x9012: b"\x02\xC8",
           0x9013: b"\x02\xC0", 0x9014: b"\x02\xD0", 0x9018: b"\x0E\x10", 0x900E: b"\x0E\x10",
           0x900F: b"\x25\x80", 0x9019: b"\x00\x00"}
    tasks = [periodic(b, 0x0F8, [0xFF, 0xFE, 0x6B, 0xEF, 0, 0, 0, 0], 0.025),
             periodic(b, 0x4DB, [0xA6, 0x3A, 0x56, 0, 0, 0, 0, 0], 0.1),
             periodic(b, 0x423, WAKE_423, 0.1)]
    t0 = time.monotonic()
    seen = {}
    try:
        while time.monotonic() - t0 < seconds:
            m = b.recv(0.1)
            if m is None:
                continue
            if m.is_extended_id and m.arbitration_id == 0x18DADBF1 and m.data[0] == 3 and m.data[1] == 0x22:
                did = (m.data[2] << 8) | m.data[3]
                d = odp.get(did)
                if d:
                    b.send(can.Message(arbitration_id=0x18DAF1DB, is_extended_id=True,
                                       data=b"\x05\x62" + bytes(m.data[2:4]) + d + b"\xAA\xAA"))
            elif m.arbitration_id in (0x155, 0x424, 0x425, 0x445):
                h = m.data.hex().upper()
                key = (m.arbitration_id, h)
                if key not in seen:
                    seen[key] = 1
                    print(f"{time.monotonic() - t0:6.2f} s  {m.arbitration_id:03X} {h}")
                else:
                    seen[key] += 1
    except KeyboardInterrupt:
        pass
    for t in tasks:
        t.stop()
    b.shutdown()
    for (arb, h), n in sorted(seen.items()):
        print(f"{arb:03X} {h}: {n}x")


def evc(seconds=60.0):
    """Samo budzenie EVC (0x423 co 100 ms), bez baterii."""
    b = bus()
    t = periodic(b, 0x423, WAKE_423, 0.1)
    try:
        time.sleep(seconds)
    except KeyboardInterrupt:
        pass
    t.stop()
    b.shutdown()


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    if cmd == "ok":
        scenario(lbc_after_s=0.8)
    elif cmd == "awaria":
        scenario(lbc_after_s=None)
    elif cmd == "spoznione":
        scenario(lbc_after_s=8.0)
    elif cmd == "obciazenie":
        flood()
    elif cmd == "sprawdz" and len(sys.argv) > 2:
        check(sys.argv[2])
    elif cmd == "bms":
        bms(float(sys.argv[2]) if len(sys.argv) > 2 else 60.0)
    elif cmd == "evc":
        evc(float(sys.argv[2]) if len(sys.argv) > 2 else 60.0)
    else:
        sys.exit(__doc__)
