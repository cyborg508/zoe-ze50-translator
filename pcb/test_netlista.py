# Płytka (pcb/zoe-rejestrator.kicad_pcb) musi mieć dokładnie sieci z netlisty prototypu.
# Uruchom w Pythonie KiCada:  kpy -m pytest pcb/test_netlista.py  (albo kpy pcb/test_netlista.py)
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import netlista  # noqa: E402

PLYTKA = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'zoe-rejestrator.kicad_pcb')


def sieci_plytki():
    import pcbnew
    b = pcbnew.LoadBoard(PLYTKA)
    out = {}
    for fp in b.GetFootprints():
        for p in fp.Pads():
            n = p.GetNetname()
            if n and p.GetNumber():
                out.setdefault(n, set()).add((fp.GetReference(), p.GetNumber()))
    return out


def test_brak_bledow_netlisty():
    _, _, bledy = netlista.wczytaj()
    assert bledy == []


def test_sieci_zgodne_z_prototypem():
    _, oczek, _ = netlista.wczytaj()
    jest = sieci_plytki()
    for net, czl in oczek.items():
        assert jest.get(net, set()) == set(czl), f'sieć {net}: brak {set(czl) - jest.get(net, set())}, nadmiar {jest.get(net, set()) - set(czl)}'
    assert set(jest) == set(oczek), f'nadmiarowe sieci: {set(jest) - set(oczek)}'


def test_wszystkie_czesci_na_plytce():
    import pcbnew
    cz, _, _ = netlista.wczytaj()
    refs = {fp.GetReference() for fp in pcbnew.LoadBoard(PLYTKA).GetFootprints()}
    assert set(cz) <= refs, f'brak na płytce: {set(cz) - refs}'


if __name__ == '__main__':
    for t in (test_brak_bledow_netlisty, test_sieci_zgodne_z_prototypem, test_wszystkie_czesci_na_plytce):
        t()
        print('OK', t.__name__)
