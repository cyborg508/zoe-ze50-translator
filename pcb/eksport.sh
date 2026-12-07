# Eksport produkcyjny dla PCBWay: DRC (musi być 0 błędów), Gerbery RS-274X, wiercenia Excellon (PTH/NPTH osobno),
# ZIP, BOM, podglądy. Eksport idzie do katalogu tymczasowego; dopiero po sprawdzeniu kompletu plików zastępuje
# pcb/produkcja/gerber i ZIP. Każdy błąd przerywa skrypt (kod ≠ 0). Użycie: bash pcb/eksport.sh
set -euo pipefail
cd "$(dirname "$0")/.."
source pcb/narzedzia.sh
P=pcb/zoe-rejestrator.kicad_pcb; O=pcb/produkcja; G=$O/gerber
T=$(mktemp -d -p "$PWD/pcb" .eksport.XXXXXX)
trap 'rm -rf "$T"' EXIT

kcli pcb drc --severity-error --exit-code-violations --format json -o pcb/podglad/drc.json $P >/dev/null 2>&1 \
  || { echo "DRC: są błędy — przerwane" >&2; exit 1; }
kcli pcb export gerbers --layers "F.Cu,B.Cu,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts" --subtract-soldermask \
  --no-x2 -o "$T/" $P >"$T/gerber.log" 2>&1 || { cat "$T/gerber.log" >&2; exit 1; }
kcli pcb export drill --format excellon --excellon-units mm --excellon-separate-th --generate-map --map-format gerberx2 \
  -o "$T/" $P >"$T/drill.log" 2>&1 || { cat "$T/drill.log" >&2; exit 1; }
rm -f "$T"/*.log

for f in F_Cu.gtl B_Cu.gbl F_Silkscreen.gto B_Silkscreen.gbo F_Mask.gts B_Mask.gbs Edge_Cuts.gm1 PTH.drl NPTH.drl; do
  [ -s "$T/zoe-rejestrator-$f" ] || { echo "brak pliku zoe-rejestrator-$f — przerwane" >&2; exit 1; }
done

(cd "$T" && zip -q nowy.zip ./*)
mkdir -p $O
rm -rf "$G" && mkdir -p "$G"
mv "$T"/nowy.zip $O/zoe-rejestrator-gerber.zip
mv "$T"/* "$G"/
python3 pcb/bom.py > $O/BOM.csv
kcli pcb export pdf --layers "F.Cu,F.SilkS,Edge.Cuts" --mode-single -o $O/wydruk_1do1.pdf $P >/dev/null 2>&1
bash pcb/podglad.sh >/dev/null 2>&1
cp pcb/podglad/gora.png pcb/podglad/dol.png pcb/podglad/nadruk.png $O/
echo "OK: $(unzip -l $O/zoe-rejestrator-gerber.zip | tail -1)"
