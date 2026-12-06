# Źródła rysunku płytki i kroków montażu

| plik | co to |
|---|---|
| `../plytka_layout.py` | rozmieszczenie elementów na płytce PY‑7×9 (otwory), sieci, kontrola kolizji → `layout.json` |
| `../montaz_kroki.py` | 220 kroków montażu generowanych z układu → `kroki.json` |
| `plytka_*.html/js` | strona „Płytka rejestratora Zoe” (rysunek) |
| `montaz_*.html/js` | strona „Montaż rejestratora Zoe” (krok po kroku) |
| `../plytka-foto.jpg` | wyprostowane zdjęcie pustej płytki (warstwa pod rysunkiem) |

Zmiana układu albo kroków: edytuj `.py`, uruchom `./build.sh`, sprawdź wynik i opublikuj ponownie **pod tymi samymi linkami**:

- rysunek: https://claude.ai/artifact/VrpUfHHtdeqmg4fPPMFKTr (z plikiem `plytka-foto.jpg`)
- kroki: https://claude.ai/artifact/NK1wRqVpWw9X6nvo2ksNRc (capability `db`, reguła `postep`: read view, write owner)

Postęp montażu trzyma baza artefaktu „kroki”: kolekcja `postep`, dokument `montaz` (`at` = id kroku, `n` = numer, `done` = lista zrobionych id).
Id kroków (`E5-07` itd.) są stabilne, dopóki nie wstawia się kroków w środek etapu — przy wstawianiu dopisuj na końcu etapu albo przenieś postęp ręcznie.
