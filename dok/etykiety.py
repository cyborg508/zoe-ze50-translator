# Litery rzędów wg nadruku na stronie, po której user faktycznie lutuje (20.11.2026):
# rzędy odwrócone względem projektu (A↔Z, B↔Y … M↔N), kolumny bez zmian.
# Projekt (layout.json, ri(), padsL/padsR) liczy dalej po staremu — zmieniają się tylko napisy.
import re

def rl(ch): return chr(155 - ord(ch))          # 'A'(65) ↔ 'Z'(90)
ROWS_DISP = [rl(chr(65 + i)) for i in range(26)]

KW = r'(?:pole|Pole|polu|pola|Pola|polem|pól|rząd|rzędu|rzędzie|rzędem|rzędy|Rzędy|rzędach|poza|między)'
ITEM = r'[A-Z](?:–[A-Z])?(?: \([^)]*\))?'
LIST = re.compile(rf'(\b{KW} )({ITEM}(?:(?:, | i |/){ITEM})*)(?![\w·′…])')

def _item(s):
    m = re.fullmatch(r'([A-Z])(?:–([A-Z]))?((?: \([^)]*\))?)', s)
    a, b, tail = m.groups()
    if b: a, b = sorted((rl(a), rl(b))); return f'{a}–{b}{tail}'
    return rl(a) + tail

def _list(m):
    parts = re.split(r'(, | i |/)', m.group(2))
    items = [_item(p) for p in parts[0::2]]
    out = items[0]
    for sep, it in zip(parts[1::2], items[1:]): out += sep + it
    return m.group(1) + out

def tr(s):
    if not s: return s
    s = re.sub(r'·([A-Z])(?![a-z])', lambda m: '·' + rl(m.group(1)), s)
    s = LIST.sub(_list, s)
    s = re.sub(r'(?<![\w·′])([A-Z]) ↔ ([A-Z])(?![\w·])', lambda m: f'{rl(m.group(1))} ↔ {rl(m.group(2))}', s)
    return s
