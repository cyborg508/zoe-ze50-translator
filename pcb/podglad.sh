# Podgląd płytki do PNG przez PDF (poppler; konwersja SVG ImageMagickiem gubi obrócone napisy).
# Użycie: bash pcb/podglad.sh  ->  pcb/podglad/{gora,dol,nadruk}.png
cd "$(dirname "$0")/.." && source pcb/narzedzia.sh
P=pcb/zoe-rejestrator.kicad_pcb; O=pcb/podglad; mkdir -p $O
pdf() { kcli pcb export pdf --layers "$2" --mode-single --exclude-drawing-sheet --include-border-title=false -o $O/$1.pdf $P >/dev/null 2>&1 \
        || kcli pcb export pdf --layers "$2" --mode-single -o $O/$1.pdf $P >/dev/null 2>&1
        pdftoppm -r 300 -png -singlefile -cropbox $O/$1.pdf $O/$1_full; }
pdf gora "F.Cu,F.SilkS,Edge.Cuts"
pdf dol "B.Cu,Edge.Cuts"
pdf nadruk "F.SilkS,F.Mask,Edge.Cuts"
python3 - <<'PY'
from PIL import Image, ImageOps
for n in ('gora', 'dol', 'nadruk'):
    im = Image.open(f'pcb/podglad/{n}_full.png').convert('RGB')
    bb = ImageOps.invert(im).getbbox()
    im.crop(bb).save(f'pcb/podglad/{n}.png')
PY
ls -la $O/gora.png $O/dol.png $O/nadruk.png
