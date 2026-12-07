# Trasowanie: eksport DSN -> Freerouting (poza Flatpakiem) -> import SES -> strefy GND -> zapis.
# Etap 1: kpy pcb/trasuj.py dsn  -> pcb/podglad/zoe.dsn
# Etap 2: freeroute -de pcb/podglad/zoe.dsn -do pcb/podglad/zoe.ses ...
# Etap 3: kpy pcb/trasuj.py ses  -> wczytuje SES, dokłada strefy GND na obu warstwach, zapisuje płytkę
import os
import sys

import pcbnew

KAT = os.path.dirname(os.path.abspath(__file__))
PLYTKA = os.path.join(KAT, 'zoe-rejestrator.kicad_pcb')
DSN = os.path.join(KAT, 'podglad', 'zoe.dsn')
SES = os.path.join(KAT, 'podglad', 'zoe.ses')
mm = pcbnew.FromMM


def strefy_gnd(b):
    gnd = b.FindNet('GND')
    bb = b.GetBoardEdgesBoundingBox()
    for warstwa in (pcbnew.F_Cu, pcbnew.B_Cu):
        z = pcbnew.ZONE(b)
        z.SetLayer(warstwa)
        z.SetNet(gnd)
        z.SetLocalClearance(mm(0.35))
        z.SetMinThickness(mm(0.3))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetThermalReliefGap(mm(0.4))
        z.SetThermalReliefSpokeWidth(mm(0.5))
        o = z.Outline()
        o.NewOutline()
        for x, y in ((bb.GetLeft(), bb.GetTop()), (bb.GetRight(), bb.GetTop()),
                     (bb.GetRight(), bb.GetBottom()), (bb.GetLeft(), bb.GetBottom())):
            o.Append(x, y)
        b.Add(z)
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())


if __name__ == '__main__':
    import argparse
    ap = argparse.ArgumentParser(description='DSN dla Freeroutingu albo import SES')
    ap.add_argument('tryb', choices=['dsn', 'ses'])
    tryb = ap.parse_args().tryb
    b = pcbnew.LoadBoard(PLYTKA)
    if tryb == 'dsn':
        # GND trasowany jak zwykła sieć (0,6 mm); wylewka GND dochodzi dopiero po trasowaniu
        if not pcbnew.ExportSpecctraDSN(b, DSN):
            sys.exit('eksport DSN nie powiódł się')
        print('DSN', DSN)
    else:
        if not os.path.exists(SES):
            sys.exit(f'brak {SES}')
        for t in list(b.GetTracks()):
            if not t.IsLocked():
                b.Remove(t)
        for z in list(b.Zones()):
            if not z.GetIsRuleArea():
                b.Remove(z)
        if not pcbnew.ImportSpecctraSES(b, SES):
            sys.exit('import SES nie powiódł się — płytka NIE została zapisana')
        # antena nad pinami 1/17: bez wylewki masy (dodawane po trasowaniu — w DSN zablokowałoby dojście do pinów)
        sys.path.insert(0, KAT)
        import rozmieszczenie as R
        from zbuduj import zakaz
        x0, y0, x1, y1 = R.ANTENA_PINY
        zakaz(b, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], tylko_wylewka=True)
        strefy_gnd(b)
        stem_w = os.path.splitext(PLYTKA)[0]
        stem_t = stem_w + '-nowa'
        pcbnew.SaveBoard(stem_t + '.kicad_pcb', b)   # najpierw kopia, potem podmiana — oryginał nietknięty przy błędzie
        os.replace(stem_t + '.kicad_pcb', PLYTKA)
        if os.path.exists(stem_t + '.kicad_pro'):
            os.replace(stem_t + '.kicad_pro', stem_w + '.kicad_pro')
        if os.path.exists(stem_t + '.kicad_prl'):
            os.remove(stem_t + '.kicad_prl')
        print('ścieżek:', len(b.GetTracks()))
