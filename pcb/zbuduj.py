# Buduje pcb/zoe-rejestrator.kicad_pcb (bez tras sygnałowych): obrys, otwory, części, sieci, klasy sieci,
# zablokowane mostki przelotów P1-P10, strefy zakazu (antena, słupki), opisy kabli.
# Uruchom w Pythonie KiCada: kpy pcb/zbuduj.py
import os
import sys

import pcbnew

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import netlista  # noqa: E402
import rozmieszczenie as R  # noqa: E402

KAT = os.path.dirname(os.path.abspath(__file__))
WYJ = os.path.join(KAT, 'zoe-rejestrator.kicad_pcb')
TMP = os.path.join(KAT, 'zoe-rejestrator-nowa.kicad_pcb')
OX, OY = 50.0, 50.0          # przesunięcie płytki na arkuszu KiCad
mm = pcbnew.FromMM


def pt(x, y):
    return pcbnew.VECTOR2I(mm(x + OX), mm(y + OY))


def biblioteka(lib):
    return lib if os.path.isabs(lib) else os.path.join(netlista.KICAD_FP, lib + '.pretty')


def linia(b, x0, y0, x1, y1, warstwa, szer=0.15):
    s = pcbnew.PCB_SHAPE(b)
    s.SetShape(pcbnew.SHAPE_T_SEGMENT)
    s.SetStart(pt(x0, y0))
    s.SetEnd(pt(x1, y1))
    s.SetLayer(warstwa)
    s.SetWidth(mm(szer))
    b.Add(s)


def napis(b, s, x, y, rozm=0.8, warstwa=pcbnew.F_SilkS, kat=0):
    t = pcbnew.PCB_TEXT(b)
    t.SetText(s)
    t.SetPosition(pt(x, y))
    t.SetLayer(warstwa)
    t.SetTextSize(pcbnew.VECTOR2I(mm(rozm), mm(rozm)))
    t.SetTextThickness(mm(rozm * 0.15))
    t.SetTextAngleDegrees(kat)
    if warstwa == pcbnew.B_SilkS:
        t.SetMirrored(True)
    b.Add(t)


def zakaz(b, punkty, warstwy=(pcbnew.F_Cu, pcbnew.B_Cu), tylko_wylewka=False, tylko_sciezki=False):
    z = pcbnew.ZONE(b)
    z.SetIsRuleArea(True)
    z.SetDoNotAllowTracks(not tylko_wylewka)
    z.SetDoNotAllowVias(not tylko_wylewka)
    z.SetDoNotAllowZoneFills(not tylko_sciezki)
    z.SetDoNotAllowPads(False)
    z.SetDoNotAllowFootprints(False)
    ls = pcbnew.LSET()
    for w in warstwy:
        ls.AddLayer(w)
    z.SetLayerSet(ls)
    o = z.Outline()
    o.NewOutline()
    for x, y in punkty:
        o.Append(mm(x + OX), mm(y + OY))
    b.Add(z)


def okrag(cx, cy, r, n=24):
    import math
    return [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def klasy_sieci(b):
    ns = b.GetDesignSettings().m_NetSettings
    dom = ns.GetDefaultNetclass()
    dom.SetTrackWidth(mm(0.3))
    dom.SetClearance(mm(0.25))
    dom.SetViaDiameter(mm(0.7))
    dom.SetViaDrill(mm(0.35))
    for nazwa, szer, odst, wzorce in (
            ('Moc', 1.0, 0.3, ['12V_IN', '12V_F', '5V']),
            ('Masa', 0.6, 0.25, ['GND']),
            ('Cewki', 0.6, 0.25, ['12V_LED', 'REL_C']),
            ('Zas3V3', 0.5, 0.25, ['3V3']),
            ('Przelot', 2.0, 0.4, ['P1', 'P5', 'P7', 'P8', 'P10']),
            ('CAN', 0.5, 0.3, ['CANH_*', 'CANL_*', 'TERM'])):
        nc = pcbnew.NETCLASS(nazwa)
        nc.SetTrackWidth(mm(szer))
        nc.SetClearance(mm(odst))
        nc.SetViaDiameter(mm(0.8 if szer >= 1 else 0.7))
        nc.SetViaDrill(mm(0.4 if szer >= 1 else 0.35))
        ns.SetNetclass(nazwa, nc)
        for w in wzorce:
            ns.SetNetclassPatternAssignment(w, nazwa)


def zbuduj():
    b = pcbnew.NewBoard(TMP)          # z projektem: klasy sieci i reguły trafiają do .kicad_pro (najpierw pod nazwą tymczasową)
    b.SetCopperLayerCount(2)
    ds = b.GetDesignSettings()
    ds.m_MinClearance = mm(0.2)
    ds.m_TrackMinWidth = mm(0.15)     # Freerouting zwęża przy padach; PCBWay: min 0,1
    ds.m_ViasMinSize = mm(0.6)
    ds.m_MinThroughDrill = mm(0.3)
    ds.m_CopperEdgeClearance = mm(0.4)
    klasy_sieci(b)

    # obrys
    for (x0, y0, x1, y1) in ((0, 0, R.W, 0), (R.W, 0, R.W, R.H), (R.W, R.H, 0, R.H), (0, R.H, 0, 0)):
        linia(b, x0, y0, x1, y1, pcbnew.Edge_Cuts, 0.1)

    czesci, sieci, bledy = netlista.wczytaj()
    assert not bledy, bledy
    nety = {}
    for n in sieci:
        ni = pcbnew.NETINFO_ITEM(b, n)
        b.Add(ni)
        nety[n] = ni
    pad_net = {(r, p): n for n, czl in sieci.items() for r, p in czl}

    fps = {}
    for ref, (lib, nazwa, wart) in czesci.items():
        fp = pcbnew.FootprintLoad(biblioteka(lib), nazwa)
        assert fp is not None, (ref, lib, nazwa)
        fp.SetReference(ref)
        fp.SetValue(wart or nazwa)
        x, y, kat = R.CZESCI[ref]
        fp.SetPosition(pt(x, y))
        fp.SetOrientationDegrees(kat)
        fp.Reference().SetTextSize(pcbnew.VECTOR2I(mm(0.8), mm(0.8)))
        fp.Reference().SetTextThickness(mm(0.15))
        for g in list(fp.GraphicalItems()):          # etykiety „K” z bibliotek diod: zbędne (jest pasek)
            if isinstance(g, pcbnew.PCB_TEXT) and g.GetText() == 'K':
                fp.Remove(g)
        if ref[0] in 'RCDZQFK' and ref not in ('C1',):
            # oznaczenie na środku korpusu, wzdłuż elementu — nie wchodzi na sąsiadów
            pady = [p.GetPosition() for p in fp.Pads()]
            fp.Reference().SetPosition(pcbnew.VECTOR2I(sum(v.x for v in pady) // len(pady),
                                                       sum(v.y for v in pady) // len(pady)))
            fp.Reference().SetTextAngleDegrees(90 if kat in (90, -90, 270) else 0)
            if ref[0] == 'Q':                          # TO-92: pionowo z prawej strony korpusu
                fp.Reference().Move(pcbnew.VECTOR2I(mm(5.2), 0))
                fp.Reference().SetTextAngleDegrees(90)
        if ref == 'C1':
            fp.Reference().SetPosition(pt(x + 1.75, y + 5.0))
        if ref in ('ESP', 'PS', 'U1', 'U2', 'SD'):
            c = fp.GetBoundingBox(False).GetCenter()
            fp.Reference().SetPosition(c if ref == 'ESP' else pcbnew.VECTOR2I(c.x, c.y + mm(2.8)))
        fp.Value().SetVisible(False)
        if ref.startswith('J'):
            fp.Reference().SetVisible(False)
        b.Add(fp)
        fps[ref] = fp
        for p in fp.Pads():
            n = pad_net.get((ref, p.GetNumber()))
            if n:
                p.SetNet(nety[n])

    # otwory montażowe + strefy zakazu wokół łba wkręta
    for i, (x, y) in enumerate(R.OTWORY):
        fp = pcbnew.FootprintLoad(biblioteka('MountingHole'), 'MountingHole_3.5mm')
        fp.SetReference(f'H{i + 1}')
        fp.Reference().SetVisible(False)
        fp.Value().SetVisible(False)
        fp.SetPosition(pt(x, y))
        b.Add(fp)
        zakaz(b, okrag(x, y, 3.6))
    # otwory na nitkę/opaskę przy kablach
    for i, (x, y) in enumerate(R.NITKA):
        fp = pcbnew.FootprintLoad(netlista.ZOE, 'Otwor_nitka_1.2')
        fp.SetReference(f'N{i + 1}')
        fp.Reference().SetVisible(False)
        fp.Value().SetVisible(False)
        fp.SetPosition(pt(x, y))
        b.Add(fp)
    # antena ESP: bez miedzi
    x0, y0, x1, y1 = R.ANTENA
    zakaz(b, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)])

    # pas 0,6 mm przy krawędziach bez ścieżek i przelotek (pady i wylewka dozwolone)
    e = 0.6
    for x0, y0, x1, y1 in ((0, 0, R.W, e), (0, R.H - e, R.W, R.H), (0, 0, e, R.H), (R.W - e, 0, R.W, R.H)):
        zakaz(b, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], tylko_sciezki=True)

    # odczep KL15: cienka ścieżka z otworu P7 (pakiet) do R1, zablokowana
    a, c = fps['J14'].Pads()[0], [p for p in fps['R1'].Pads() if p.GetNumber() == '1'][0]
    t = pcbnew.PCB_TRACK(b)
    t.SetStart(a.GetPosition())
    t.SetEnd(c.GetPosition())
    t.SetWidth(mm(0.6))
    t.SetLayer(pcbnew.B_Cu)
    t.SetNet(a.GetNet())
    t.SetLocked(True)
    b.Add(t)

    # mostki przelotów P1-P10: krótkie, szerokie, na obu warstwach, zablokowane
    for zew, wew in (('J9', 'J10'), ('J11', 'J12'), ('J13', 'J14'), ('J15', 'J16'), ('J17', 'J18')):
        a, c = fps[zew].Pads()[0], fps[wew].Pads()[0]
        for warstwa in (pcbnew.F_Cu, pcbnew.B_Cu):
            t = pcbnew.PCB_TRACK(b)
            t.SetStart(a.GetPosition())
            t.SetEnd(c.GetPosition())
            t.SetWidth(mm(2.0))
            t.SetLayer(warstwa)
            t.SetNet(a.GetNet())
            t.SetLocked(True)
            b.Add(t)

    # opisy kabli: nad każdym otworem
    for ref, opis, _pole, _fp in netlista.KABLE:
        x, y = R.KABLE[ref]
        napis(b, opis, x, y - 2.1, 0.8)
    napis(b, 'ZEWN: AUTO   WEWN: PAKIET', 14.0, 68.2, 0.8)
    napis(b, 'REJESTRATOR ZOE v1 2026-11', 47.0, 68.3, 0.9)
    return b


if __name__ == '__main__':
    import json
    b = zbuduj()
    pcbnew.SaveBoard(TMP, b)
    # masa jest prowadzona ścieżkami, więc „głodna” termika w wylewce to tylko ostrzeżenie
    stem_t, stem_w = os.path.splitext(TMP)[0], os.path.splitext(WYJ)[0]
    d = json.load(open(stem_t + '.kicad_pro'))
    d['board']['design_settings']['rule_severities']['starved_thermal'] = 'warning'
    json.dump(d, open(stem_t + '.kicad_pro', 'w'), indent=2)
    # dopiero teraz podmiana: przy błędzie wyżej poprzednia płytka zostaje nietknięta
    os.replace(TMP, WYJ)
    os.replace(stem_t + '.kicad_pro', stem_w + '.kicad_pro')
    if os.path.exists(stem_t + '.kicad_prl'):
        os.remove(stem_t + '.kicad_prl')
    print('zapisano', WYJ, 'części:', len(b.GetFootprints()), 'sieci:', b.GetNetCount())
