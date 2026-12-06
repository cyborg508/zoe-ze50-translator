#!/bin/sh
# Składa dok/plytka.html i dok/montaz.html ze źródeł w dok/src/.
# Użycie (z katalogu dok/src): ./build.sh   — potem opublikować ponownie pod tymi samymi linkami (patrz README.md).
set -e
cd "$(dirname "$0")"
python3 ../plytka_layout.py layout.json      # układ + kontrola kolizji
python3 ../montaz_kroki.py kroki.json        # kroki montażu z układu
python3 - <<'PY'
import json
L = open('layout.json').read(); K = open('kroki.json').read()
open('../plytka.html', 'w').write(open('plytka_head.html').read() + open('plytka_body.html').read()
    + '<script>\n' + open('plytka_script.js').read().replace('__DATA__', L).replace('__WIRES__', json.dumps([k['wire'] for k in json.loads(K)['steps'] if k.get('wire') and k['wire'].get('net')], ensure_ascii=False)) + '\n</script>\n')
open('../montaz.html', 'w').write(open('montaz_head.html').read() + open('montaz_body.html').read()
    + '<script>\n' + open('montaz_script.js').read().replace('__LAYOUT__', L).replace('__STEPS__', K) + '\n</script>\n')
print('zbudowane: dok/plytka.html, dok/montaz.html')
PY
