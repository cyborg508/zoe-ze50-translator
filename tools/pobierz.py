#!/usr/bin/env python3
"""Pobiera logi z rejestratora Zoe przez Wi-Fi (tylko biblioteka standardowa).

    python3 pobierz.py http://192.168.0.123              # do ./logi_zoe
    python3 pobierz.py http://192.168.0.123 --do ~/zoe-bateria/logi/rejestrator
    python3 pobierz.py http://192.168.0.123 --usun --haslo XYZ   # po pobraniu usuwa z karty

Pomija pliki, które już są lokalnie w tym samym rozmiarze. zdarzenia.txt pobiera zawsze.
Bieżącej sesji (auto nie śpi) nigdy nie usuwa.
"""
import argparse
import json
import os
import sys
import urllib.parse
import urllib.request


def get_json(base, path):
    with urllib.request.urlopen(base + path, timeout=15) as r:
        return json.load(r)


def download(base, name, dest):
    tmp = dest + ".czesc"
    url = f"{base}/pobierz?n={urllib.parse.quote(name)}"
    with urllib.request.urlopen(url, timeout=60) as r, open(tmp, "wb") as f:
        while chunk := r.read(64 * 1024):
            f.write(chunk)
    os.replace(tmp, dest)


def delete(base, name, password):
    q = urllib.parse.urlencode({"n": name, "haslo": password})
    req = urllib.request.Request(f"{base}/usun?{q}", method="POST")
    with urllib.request.urlopen(req, timeout=15) as r:
        return r.status == 200


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("adres", help="np. http://192.168.0.123")
    ap.add_argument("--do", default="logi_zoe", help="katalog docelowy")
    ap.add_argument("--usun", action="store_true", help="usuń z karty pliki pobrane w całości")
    ap.add_argument("--haslo", default="", help="http_haslo z zoe.cfg (wymagane z --usun)")
    a = ap.parse_args()

    base = a.adres.rstrip("/")
    os.makedirs(os.path.expanduser(a.do), exist_ok=True)
    stan = get_json(base, "/api/stan")
    current = f"s{stan['sesja_nr']:05d}" if stan["sesja"] else None
    pliki = get_json(base, "/api/pliki")["pliki"]

    nowe = pominiete = usuniete = 0
    for p in sorted(pliki, key=lambda p: p["n"]):
        name, size = p["n"], p["b"]
        dest = os.path.join(os.path.expanduser(a.do), name)
        same = os.path.exists(dest) and os.path.getsize(dest) == size
        if same and name != "zdarzenia.txt":
            pominiete += 1
        else:
            print(f"pobieram {name} ({size / 1048576:.1f} MB)")
            download(base, name, dest)
            nowe += 1
        whole = os.path.getsize(dest) == size
        is_current = current is not None and name.startswith(current)
        if a.usun and whole and name != "zdarzenia.txt" and not is_current:
            if delete(base, name, a.haslo):
                usuniete += 1
    print(f"pobrane: {nowe}, już były: {pominiete}, usunięte z karty: {usuniete}")
    if stan["alarm_budzenia"]:
        print("UWAGA: rejestrator zgłasza alarm budzenia baterii - zajrzyj do zdarzenia.txt")


if __name__ == "__main__":
    try:
        main()
    except OSError as e:
        sys.exit(f"błąd połączenia: {e}")
