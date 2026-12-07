# DRC płytki: podsumowanie naruszeń (bez niepołączonych) i liczba niepołączonych. Użycie: bash pcb/drc.sh [--all]
cd "$(dirname "$0")/.." && source pcb/narzedzia.sh
kcli pcb drc ${1:+--severity-all} --severity-error --format json -o pcb/podglad/drc.json pcb/zoe-rejestrator.kicad_pcb >/dev/null 2>&1
python3 - <<'PY'
import json
from collections import Counter
d = json.load(open('pcb/podglad/drc.json'))
v = d['violations']
print('naruszenia', len(v), dict(Counter(x['type'] for x in v)), '| niepołączone', len(d.get('unconnected_items', [])))
seen = set()
for x in v:
    k = (x['type'], tuple(i['description'] for i in x['items']))
    if k in seen: continue
    seen.add(k); print(' ', x['type'], '|', ' / '.join(i['description'] for i in x['items']))
PY
