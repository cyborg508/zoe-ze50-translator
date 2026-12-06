const D = __DATA__;
// przewody z kroków montażu (a → via → b) — rysunek pokazuje to, co się faktycznie lutuje
const WIRES = __WIRES__;
const NS = 'http://www.w3.org/2000/svg';
const svg = document.getElementById('svg');
const el = (tag, attrs, parent = svg) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); parent.appendChild(e); return e; };
const txt = (parent, x, y, s, size, fill, anchor = 'middle', extra = {}) => { const t = el('text', Object.assign({ x, y, 'font-size': size, fill, 'text-anchor': anchor }, extra), parent); t.textContent = s; return t; };
const P = 2.54, xc = c => 6.9 + (c - 1) * P, yr = r => 3.25 + (r - 1) * P;
// Litery rzędów wg nadruku usera (rzędy odwrócone, 20.11.2026); D.rows zostaje kluczem projektu.
const RL = D.rows.map(c => String.fromCharCode(155 - c.charCodeAt(0)));
const hole = (c, r) => D.cols[c - 1] .replace("'", '′') + '·' + RL[r - 1];
const PADX = { L: [0.8, 4.4], R: [85.6, 89.2] };

// ---------- nazwy sieci i opisy elementów ----------
const NET = {
  '12V_IN': ['+12 V z aku', '#e5484d', 'pow'], '12V_F': ['+12 V za diodą D1', '#e5484d', 'pow'],
  '12V_LED': ['+12 V cewek i kontrolek (za F1)', '#ff7a59', 'pow'], '5V': ['5 V z Pololu', '#f19a3e', 'pow'], '3V3': ['3,3 V z ESP', '#e9cf3a', 'pow'],
  'GND': ['masa', '#4a4f4c', 'gnd'],
  'CANH_A': ['CAN‑H auta (wiązka, pin 6)', '#45c46a', 'can'], 'CANL_A': ['CAN‑L auta (wiązka, pin 12)', '#b9bec3', 'can'],
  'CANH_P': ['CAN‑H do pakietu (pin 6)', '#45c46a', 'can'], 'CANL_P': ['CAN‑L do pakietu (pin 12)', '#b9bec3', 'can'],
  'TERM': ['terminacja 120 Ω (przez K2)', '#45c46a', 'can'], 'CANH_B': ['CAN‑H BMS (X)', '#2fa35a', 'can'], 'CANL_B': ['CAN‑L BMS (Y)', '#9aa0a6', 'can'],
  'P1': ['pin 1 KL30', '#b58cff', 'pass'], 'P5': ['pin 5 masa pakietu', '#b58cff', 'pass'], 'P7': ['pin 7 KL15', '#b58cff', 'pass'],
  'P8': ['pin 8', '#b58cff', 'pass'], 'P10': ['pin 10', '#b58cff', 'pass'],
  'TX_A': ['TX CAN auta (GPIO2)', '#6cc4ff', 'sig'], 'RX_A': ['RX CAN auta (GPIO3)', '#6cc4ff', 'sig'],
  'TX_B': ['TX CAN BMS (GPIO10)', '#6cc4ff', 'sig'], 'RX_B': ['RX CAN BMS (GPIO11)', '#6cc4ff', 'sig'],
  'STBY': ['STBY (GPIO5)', '#6cc4ff', 'sig'], 'RS': ['Rs obu modułów CAN', '#6cc4ff', 'sig'],
  'SD_CS': ['karta: CS (GPIO18)', '#6cc4ff', 'sig'], 'SD_SCK': ['karta: CLK (GPIO19)', '#6cc4ff', 'sig'],
  'SD_MOSI': ['karta: DI (GPIO20)', '#6cc4ff', 'sig'], 'SD_MISO': ['karta: DO (GPIO21)', '#6cc4ff', 'sig'],
  'KL15': ['KL15 po dzielniku → GPIO0', '#6cc4ff', 'sig'], 'S1': ['S1 z pulpitu', '#6cc4ff', 'sig'], 'S1_IN': ['S1 po filtrze → GPIO6', '#6cc4ff', 'sig'],
  'STAN': ['stan K2 → GPIO4', '#6cc4ff', 'sig'], 'REL': ['REL (GPIO1)', '#6cc4ff', 'sig'], 'Q1B': ['baza Q1', '#6cc4ff', 'sig'],
  'REL_C': ['minus cewek K1/K2 i żółta kontrolka', '#ff8ad8', 'rel'],
  'ZIEL_B': ['zielona: GPIO22 → R13', '#6cc4ff', 'sig'], 'ZIEL_Q': ['baza Q2', '#6cc4ff', 'sig'],
  'CZ_B': ['czerwona: GPIO23 → R12', '#6cc4ff', 'sig'], 'CZ_Q': ['baza Q3', '#6cc4ff', 'sig'],
  'ZIEL': ['katoda zielonej kontrolki', '#ff8ad8', 'rel'], 'CZERW': ['katoda czerwonej kontrolki', '#ff8ad8', 'rel'],
};
const PADTXT = {
  L: { B: '+ kontrolek', C: 'S1', D: 'masa pulpitu', E: 'zielona', F: 'czerwona', G: 'żółta', I: 'pin 1 KL30', J: 'pin 5 masa', K: 'pin 7 KL15', L: 'pin 8', M: 'pin 10',
       O: 'ekran CAN', P: 'pin 6 CAN‑H', Q: 'pin 12 CAN‑L', U: '+12 V aku', V: 'masa aku' },
  R: { I: 'pin 1 KL30', J: 'pin 5 masa', K: 'pin 7 KL15', L: 'pin 8', M: 'pin 10', O: 'ekran CAN', P: 'pin 6 CAN‑H', Q: 'pin 12 CAN‑L', R: 'X  BMS‑H', S: 'Y  BMS‑L' },
};
const PADGRP = { L: { B: 'pulpit', C: 'pulpit', D: 'pulpit', E: 'pulpit', F: 'pulpit', G: 'pulpit', U: 'zasilanie', V: 'zasilanie' } };
const DESC = {
  ESP: 'Na prostych goldpinach, bez podstawek. USB‑C w prawo, antena z lewej: nad anteną i 5 mm wokół nie prowadź drutów. Piny w rzędach W (górny) i N (dolny), kolumny L–A′.',
  SD: 'Piny w kolumnie H: CD w H·Z, 5V (VCC) w H·S. Gniazdo karty w górę, karta wsuwana od górnej krawędzi płytki. VCC z 5 V; +3V3 i CD zostają wolne.',
  U2: 'Strona BMS. Prosta listwa pinami w dół w rzędzie L, szpilki CAN w rzędzie E. Para X/Y z pakietu (prawa krawędź) kończy się na H/L modułu; po stronie wiązki X/Y niepodłączone, żeby nie przedłużać magistrali BMS. Zworkę 120R zdjąć, Phoenix wylutować.',
  U1: 'Strona auta. Para z wiązki (pin 6/12) idzie na H/L modułu, a stąd na COM przekaźnika K1. Zworkę 120R zdjąć, Phoenix wylutować.',
  K1: 'TQ2‑12V. W spoczynku styki 8↔7 i 3↔4 są zwarte: CAN auta przechodzi do pakietu jak bez puszki. Cewka: + pin 1, − pin 10.',
  K2: 'TQ2‑12V. Załączony: 8↔9 wpina 120 Ω między CAN‑H i CAN‑L auta, a 3↔2 zwiera STAN do masy, więc ESP widzi, że przekaźniki ciągną. Cewka: + pin 1, − pin 10.',
  D1: '1N4007 — chroni przed odwrotnym podłączeniem aku. Pasek (katoda) w E·F.', D2: 'P6KE27A (TVS) — ścina przepięcia na 12 V. Pasek (katoda) w F·D, anoda do masy.',
  C1: '100 µF/50 V na stojąco, plus w H·F. Po testach podklej u podstawy.', F1: 'MF‑R025 — bezpiecznik polimerowy 0,25 A na gałęzi cewek i kontrolek pulpitu.',
  PS: 'Pololu D24V5F5 na stojąco, cztery piny w rzędzie A: SHDN (wolny), VIN, GND, VOUT.',
  R1: '27 kΩ — wejście KL15 z pinu 7. Z R2 robi dzielnik 12 V → 3,2 V.', R2: '10 kΩ dzielnika KL15 do masy (nóżka w rzędzie M = szyna masy).',
  Z1: 'Zener 3,3 V na wejściu KL15. Pasek (katoda) w G·J, anoda w G·M na szynie masy.', C2: '100 nF filtr KL15, nóżka masy w H·M.',
  R3: '1 kΩ — wejście S1 z pulpitu.', R4: '10 kΩ podciągnięcia S1 do 3,3 V.', C3: '100 nF filtr S1.',
  R5: '10 kΩ podciągnięcia TX CAN auta: przy starcie ESP linia stoi w stanie recesywnym.', R6: '10 kΩ podciągnięcia TX CAN BMS.',
  R7: '1 kΩ z GPIO5 do nóżki Rs obu modułów CAN. Stan wysoki = sprzętowy tryb samego nasłuchu.',
  R8: '10 kΩ podciągnięcia STAN do 3,3 V.', C4: '100 nF filtr STAN.', R9: '120 Ω terminacji CAN auta, włączany przez K2 tylko w trybie NASZ.',
  Q1: 'BC337 cewek K1+K2. C w C′·B, B w D′·B, E w E′·B (płaska strona w dół rysunku).',
  R10: '1 kΩ do bazy Q1 z GPIO1.', R11: '10 kΩ baza–masa: przy starcie ESP Q1 jest zamknięty i przekaźniki puszczone.',
  D3: '1N4148 od spodu, wprost na pinach cewki K1: anoda pin 10, pasek pin 1.', D4: '1N4148 od spodu, wprost na pinach cewki K2: anoda pin 10, pasek pin 1.',
  C5: '100 nF od spodu na pinach GND–3V3 listwy U2.', C6: '100 nF od spodu na pinach GND–3V3 listwy U1.',
  Q2: 'BC337 zielonej kontrolki. E w R·Y, B w S·Y, C w T·Y (płaska strona w górę rysunku).', Q3: 'BC337 czerwonej kontrolki. C w L·Y, B w M·Y, E w N·Y (płaska strona w dół rysunku).',
  R12: '1 kΩ na stojąco: korpus nad O·Y, odgięta nóżka w O·X obok GPIO23.', R13: '1 kΩ na stojąco: korpus nad Q·Y, odgięta nóżka w Q·X obok GPIO22.',
};

const SHORT = { ESP: 'mikrokontroler: oba CAN, karta, Wi‑Fi', SD: 'zapis logów (SPI)', U1: 'nasłuch CAN auta (piny 6/12)', U2: 'nasłuch CAN BMS (X/Y)',
  K1: 'przelot CAN auta do pakietu (styki NC)', K2: 'wpina 120 Ω i daje sygnał STAN', Q2: 'klucz zielonej kontrolki', Q3: 'klucz czerwonej kontrolki', Q1: 'klucz cewek K1 i K2', PS: 'przetwornica 12 V → 5 V' };
// ---------- mapa: otwór -> sieć ----------
const holeNet = {};
const ptXY = q => {
  if (q[0] === 'L' || q[0] === 'R') return [q[0] === 'L' ? 2.6 : 87.4, yr(q[1])];
  if (typeof q[0] === 'string') { const p = D.parts.find(z => z.ref === q[0]); const c = p.extra.chip; return [c[2] - 0.7, c[1] + 0.7]; }
  return [xc(q[0]), yr(q[1])];
};
const ptKey = q => q.join(',');
Object.entries(D.nets).forEach(([n, [, pts]]) => pts.forEach(q => { (holeNet[ptKey(q)] ||= []).push(n); }));

// ---------- warstwy ----------
const L = {};
['foto', 'board', 'zones', 'gnd', 'pow', 'parts', 'can', 'pass', 'sig', 'rel', 'pads', 'lbl'].forEach(k => L[k] = el('g', { class: 'grp-' + k }));
const NETG = { pow: L.pow, gnd: L.gnd, can: L.can, pass: L.pass, sig: L.sig, rel: L.rel };

// płytka
el('rect', { x: 0, y: 0, width: 90, height: 70, rx: 1.4, fill: '#1f5a3a', stroke: '#123824', 'stroke-width': .4 }, L.board);
const defs = el('defs', {});
const pat = el('pattern', { id: 'h', width: P, height: P, patternUnits: 'userSpaceOnUse', x: 6.9 - P / 2, y: 3.25 - P / 2 }, defs);
el('circle', { cx: P / 2, cy: P / 2, r: .78, fill: '#b9bdb3', opacity: .5 }, pat);
el('circle', { cx: P / 2, cy: P / 2, r: .38, fill: '#163e29' }, pat);
el('rect', { x: 6.9 - P / 2, y: 3.25 - P / 2, width: 31 * P, height: 26 * P, fill: 'url(#h)' }, L.board);
[[3.2, 2.7], [86.8, 2.7], [3.2, 67.3], [86.8, 67.3]].forEach(([x, y]) => el('circle', { cx: x, cy: y, r: 1.5, fill: '#0e1511', stroke: '#9aa39b', 'stroke-width': .25 }, L.board));
D.cols.forEach((s, i) => txt(L.board, xc(i + 1), 1.55, s.replace("'", ''), 1.05, '#8fc3a2'));
RL.forEach((s, i) => txt(L.board, 84.9, yr(i + 1) + .38, s, 1.05, '#8fc3a2'));
const ph = el('image', { href: 'plytka-foto.jpg', x: 0, y: 0, width: 90, height: 70, preserveAspectRatio: 'none' }, L.foto);
L.foto.style.display = 'none';

// wymiary i strony
const dim = (x1, y1, x2, y2, t, tx, ty, rot) => { el('line', { x1, y1, x2, y2, stroke: 'var(--muted)', 'stroke-width': .2 }, L.zones); txt(L.zones, tx, ty, t, 1.8, 'var(--muted)', 'middle', rot ? { transform: `rotate(-90 ${tx} ${ty})` } : {}); };
dim(0, -3.2, 90, -3.2, '90 mm', 45, -4.2);
txt(L.zones, -13, -4.6, 'STRONA AUTA', 1.8, 'var(--fg)', 'middle', { 'font-weight': 600, 'letter-spacing': .2 });
txt(L.zones, -13, -2.6, 'wiązka · zasilanie · pulpit', 1.3, 'var(--muted)');
txt(L.zones, 103, -4.6, 'STRONA PAKIETU', 1.8, 'var(--fg)', 'middle', { 'font-weight': 600, 'letter-spacing': .2 });
txt(L.zones, 103, -2.6, 'przedłużka do ZE50', 1.3, 'var(--muted)');
txt(L.zones, 45, 74.6, 'dolna krawędź: ściana z dławikami (w aucie na dole puszki)', 1.5, 'var(--muted)');

// strefy od spodu
{ // pas przelotów: od górnego (pin 1) do dolnego (pin 10) przewodu, z zapasem 1,15 mm
  const up = D.routes.P1.map(([c, r], i, a) => [i === 0 ? .6 : i === a.length - 1 ? 89.4 : xc(c), yr(r) - 1.15]);
  const dn = D.routes.P10.map(([c, r], i, a) => [i === 0 ? .6 : i === a.length - 1 ? 89.4 : xc(c), yr(r) + 1.15]).reverse();
  el('polygon', { points: [...up, ...dn].map(p => p.join(',')).join(' '), fill: '#b58cff', opacity: .14, stroke: '#b58cff', 'stroke-width': .2, 'stroke-dasharray': '1 .7' }, L.zones); }
el('line', { x1: xc(1), y1: yr(14), x2: xc(31), y2: yr(14), stroke: '#0b0d0c', 'stroke-width': .7, 'stroke-dasharray': '1.6 .6', opacity: .9 }, L.zones);
txt(L.zones, xc(26), yr(14) - .55, 'szyna masy od spodu (rząd M)', 1.0, '#cfe3d6');

// słupki obudowy
D.posts.forEach(([c, r]) => {
  const g = el('g', {}, L.zones);
  el('circle', { cx: xc(c), cy: yr(r), r: 2.8, fill: 'none', stroke: '#ffd36b', 'stroke-width': .2, 'stroke-dasharray': '.6 .5' }, g);
  el('circle', { cx: xc(c), cy: yr(r), r: 1.75, fill: '#0e1511', stroke: '#ffd36b', 'stroke-width': .35 }, g);
  txt(g, xc(c), yr(r) + (r < 5 ? 4.3 : -3.4), 'słupek ' + hole(c, r), 1.0, '#ffd36b');
  el('title', {}, g).textContent = 'Otwór ' + hole(c, r) + ' rozwiercić do Ø3,5 — wkręt w słupek KM‑178G. Krąg przerywany = łeb wkręta, od spodu słupek Ø6: tu nic nie lutujesz.';
});

// ---------- elementy ----------
const FILL = { ESP: '#1b1f25', SD: '#22344d', U1: '#33294a', U2: '#33294a', PS: '#203f73' };
const partG = {};
const pinDot = (g, c, r, used) => el('circle', { cx: xc(c), cy: yr(r), r: .55, fill: used ? '#d8c27a' : '#8c8f86', stroke: '#3b3220', 'stroke-width': .12 }, g);
D.parts.forEach(p => {
  const [x0, y0, x1, y1] = p.body, w = x1 - x0, h = y1 - y0, bottom = p.side === 'bottom';
  const g = el('g', { class: 'part', 'data-ref': p.ref, tabindex: 0, role: 'button', 'aria-label': p.ref + ' ' + (p.label || '') }, L.parts);
  partG[p.ref] = g;
  el('title', {}, g).textContent = p.ref + ' ' + (p.label || '') + (bottom ? ' (od spodu)' : '');
  if (p.kind === 'module') {
    el('rect', { class: 'body', x: x0, y: y0, width: w, height: h, rx: .7, fill: FILL[p.ref] || '#222', stroke: '#090b0a', 'stroke-width': .3, opacity: .93 }, g);
    if (p.ref === 'ESP') {
      const a = p.extra.ant, u = p.extra.usb;
      el('rect', { x: a[0], y: a[1], width: a[2] - a[0], height: a[3] - a[1], fill: 'url(#ant)', stroke: '#6cc4ff', 'stroke-width': .25, 'stroke-dasharray': '.8 .5' }, g);
      txt(g, (a[0] + a[2]) / 2, (a[1] + a[3]) / 2, 'antena', 1.15, '#9fd6ff', 'middle', { transform: `rotate(-90 ${(a[0] + a[2]) / 2} ${(a[1] + a[3]) / 2})` });
      el('rect', { x: u[0], y: u[1], width: u[2] - u[0], height: u[3] - u[1], rx: 1.2, fill: '#a7adb3', stroke: '#2d3136', 'stroke-width': .25 }, g);
      txt(g, (u[0] + u[2]) / 2, (u[1] + u[3]) / 2 + .45, 'USB‑C', 1.15, '#1b1f25');
      el('rect', { x: 45, y: 15.2, width: 22, height: 14.6, rx: .4, fill: '#2a2e35', stroke: '#4a5058', 'stroke-width': .2 }, g);
      txt(g, 56, 21.4, 'ESP32‑C6', 2.1, '#f1f3ef', 'middle', { 'font-weight': 600 });
      txt(g, 56, 24.0, 'Waveshare DEV‑KIT‑N8', 1.15, '#b9c2bb');
    } else if (p.ref === 'SD') {
      const s = p.extra.slot;
      el('rect', { x: x0 + 2.5, y: y0 + 4, width: 13.5, height: 15, rx: .4, fill: '#8f969c', opacity: .55 }, g);
      el('path', { d: `M${(s[0] + s[2]) / 2} ${s[1] + .4} l-1.2 1.6 h2.4 z`, fill: '#9fd6ff' }, g);
      txt(g, (x0 + x2(p)) / 2, y0 + 9.3, 'microSD', 1.9, '#f1f3ef', 'middle', { 'font-weight': 600 });
      txt(g, (x0 + x2(p)) / 2, y0 + 11.6, 'KAmodMicroSD', 1.1, '#cdd6cf');
      txt(g, (s[0] + s[2]) / 2, s[3] + 1.6, 'karta wsuwana od góry', 1.0, '#9fd6ff');
    } else if (p.ref === 'U1' || p.ref === 'U2') {
      const c = p.extra.chip, j = p.extra.jmp;
      el('rect', { x: c[0], y: c[1], width: c[2] - c[0], height: c[3] - c[1], rx: .3, fill: '#111' }, g);
      txt(g, c[2] - .7, c[1] + 1.9, 'Rs', 1.0, '#9fd6ff', 'end');
      el('circle', { cx: c[2] - .7, cy: c[1] + .7, r: .35, fill: '#6cc4ff' }, g);
      el('rect', { x: j[0], y: j[1], width: j[2] - j[0], height: j[3] - j[1], fill: 'none', stroke: '#ff6b6b', 'stroke-width': .25 }, g);
      el('path', { d: `M${j[0]} ${j[1]} L${j[2]} ${j[3]} M${j[2]} ${j[1]} L${j[0]} ${j[3]}`, stroke: '#ff6b6b', 'stroke-width': .25 }, g);
      txt(g, j[2] + .5, j[1] + 1.9, '120R', 1.0, '#ff9b9b', 'start');
      const cx = (x0 + x1) / 2;
      txt(g, cx, y0 + 25.4, p.ref, 1.9, '#f1f3ef', 'middle', { 'font-weight': 600 });
      txt(g, cx, y0 + 18.2, p.ref === 'U1' ? 'AUTO' : 'BMS', 1.25, '#d6c9f5', 'middle', { 'font-weight': 600 });
      el('rect', { x: x0 + .6, y: y1 + .1, width: w - 1.2, height: 3.4, fill: 'none', stroke: '#9aa39b', 'stroke-width': .2, 'stroke-dasharray': '.6 .5' }, g);
      txt(g, cx, y1 + 2.3, 'bez Phoenix', .95, '#c7cfc8');
    } else if (p.ref === 'PS') {
      txt(g, (x0 + x1) / 2, y0 - .6, 'Pololu 5 V (pionowo)', 1.1, '#cfe0ff');
    }
  } else if (p.kind === 'relay') {
    el('rect', { class: 'body', x: x0, y: y0, width: w, height: h, rx: .6, fill: '#26282a', stroke: '#090b0a', 'stroke-width': .3, opacity: .95 }, g);
    el('rect', { x: x0 + .5, y: y0 + .5, width: .8, height: h - 1, fill: '#d8d8d8', opacity: .8 }, g);
    txt(g, (x0 + x1) / 2, (y0 + y1) / 2 - .1, p.ref, 1.9, '#f1f3ef', 'middle', { 'font-weight': 600 });
    txt(g, (x0 + x1) / 2, (y0 + y1) / 2 + 1.7, 'TQ2‑12V', 1.05, '#b9c2bb');
    p.pins.forEach(([c, r, n]) => txt(g, xc(c), yr(r) + (r === p.pins[0][1] ? 1.7 : -1.0), n, .9, '#f6e7a8'));
  } else {
    const [a, b] = [p.pins[0], p.pins[1]];
    const lead = el('line', { x1: xc(a[0]), y1: yr(a[1]), x2: xc(p.pins[p.pins.length - 1][0]), y2: yr(p.pins[p.pins.length - 1][1]), stroke: '#c8ccc4', 'stroke-width': .32, 'stroke-dasharray': bottom ? '.5 .4' : '' }, g);
    const C = { res: '#d8c095', diode: p.label === 'P6KE27A' || p.label === '1N4007' ? '#2a2b2d' : '#e08a3c', cap: '#e3b64a', elko: '#283651', ptc: '#d9a52a', to92: '#202224' }[p.kind] || '#999';
    const sty = bottom ? { fill: 'none', stroke: C === '#2a2b2d' ? '#cfcfcf' : C, 'stroke-width': .3, 'stroke-dasharray': '.6 .4' } : { fill: C, stroke: '#0c0d0c', 'stroke-width': .2 };
    if (p.kind === 'elko') { el('circle', Object.assign({ class: 'body', cx: (x0 + x1) / 2, cy: (y0 + y1) / 2, r: w / 2 }, sty), g); txt(g, xc(a[0]) - .1, yr(a[1]) - 1.2, '+', 1.6, '#f1f3ef'); }
    else if (p.kind === 'to92') {
      const flatTop = p.pins[0][2] === 'E' && p.ref === 'Q2';
      el('path', Object.assign({ class: 'body', d: flatTop
        ? `M${x0} ${y0} H${x1} V${y1 - 1.2} Q${(x0 + x1) / 2} ${y1 + 1} ${x0} ${y1 - 1.2} Z`
        : `M${x0} ${y1} H${x1} V${y0 + 1.2} Q${(x0 + x1) / 2} ${y0 - 1} ${x0} ${y0 + 1.2} Z` }, sty), g);
    } else el('rect', Object.assign({ class: 'body', x: x0, y: y0, width: w, height: h, rx: Math.min(w, h) / 2.2 }, sty), g);
    if (p.kind === 'diode' && !bottom) {
      const k = p.pins.find(q => q[2] === 'K'), horiz = a[1] === b[1];
      const kx = xc(k[0]), ky = yr(k[1]);
      if (horiz) { const bx = kx > (x0 + x1) / 2 ? x1 - 1.1 : x0 + .4; el('rect', { x: bx, y: y0, width: .7, height: h, fill: '#e9e9e9' }, g); }
      else { const by = ky > (y0 + y1) / 2 ? y1 - 1.0 : y0 + .3; el('rect', { x: x0, y: by, width: w, height: .6, fill: '#e9e9e9' }, g); }
    }
    const horiz = a[1] === b[1];
    const lx = (x0 + x1) / 2, ly = (y0 + y1) / 2;
    if (p.kind === 'res' && !p.standing) txt(g, lx, ly + .38, p.label, horiz ? 1.15 : 1.0, '#2b2418', 'middle', horiz ? {} : { transform: `rotate(-90 ${lx} ${ly + .38})` });
    const lab = p.ref + (p.kind === 'res' && !p.standing ? '' : ' ' + p.label);
    const tx = horiz ? lx : x1 + .5, ty = horiz ? (p.kind === 'to92' ? y1 + 1.7 : y0 - .5) : ly + .4;
    if (!bottom) txt(L.lbl, p.kind === 'to92' && p.ref !== 'Q1' ? lx : tx, p.ref === 'Q1' ? y0 - .6 : (p.kind === 'to92' ? (p.ref === 'Q2' ? y1 + 1.6 : y1 + 1.6) : ty), p.kind === 'res' && !p.standing ? p.ref : (p.kind === 'to92' ? p.ref : lab), 1.0, '#eef3ee', horiz || p.kind === 'to92' ? 'middle' : 'start');
  }
  p.pins.forEach(([c, r]) => { if (!bottom) pinDot(g, c, r, !!holeNet[c + ',' + r] || p.ref === 'ESP' || p.kind === 'relay'); });
});
function x2(p) { return p.body[2]; }
const antPat = el('pattern', { id: 'ant', width: 1.2, height: 1.2, patternUnits: 'userSpaceOnUse', patternTransform: 'rotate(45)' }, defs);
el('rect', { width: 1.2, height: 1.2, fill: '#1b1f25' }, antPat); el('line', { x1: 0, y1: 0, x2: 0, y2: 1.2, stroke: '#2f5a78', 'stroke-width': .5 }, antPat);

// opisy pinów modułów
const esp = D.parts.find(p => p.ref === 'ESP');
const USED_ESP = new Set(['3V3', 'G4', 'G5', 'G6', 'G0', 'G1', 'G10', 'G11', 'G2', 'G3', '5V', 'GND', 'G23', 'G22', 'G21', 'G20', 'G19', 'G18']);
esp.pins.forEach(([c, r, n]) => { if (USED_ESP.has(n)) txt(L.lbl, xc(c), r === 4 ? yr(r) + 1.75 : yr(r) - 1.0, n.replace(/^G(\d+)$/, '$1'), .95, '#f6e7a8'); });
['SD', 'U1', 'U2', 'PS'].forEach(ref => { const p = D.parts.find(z => z.ref === ref); p.pins.forEach(([c, r, n]) => {
  if (ref === 'SD') txt(L.lbl, xc(c) - .9, yr(r) + .35, n, .95, '#f6e7a8', 'end');
  else if (ref === 'PS') txt(L.lbl, xc(c), yr(r) + 1.75, n, .8, '#f6e7a8');
  else txt(L.lbl, xc(c), r === 15 ? yr(r) + 1.75 : yr(r) - .95, n.replace('CAN', ''), .9, '#f6e7a8');
}); });

// ---------- pola krawędziowe ----------
const padG = {};
['L', 'R'].forEach(side => {
  for (let r = 2; r <= 25; r++) {
    const key = D.rows[r - 1], info = (side === 'L' ? D.padsL : D.padsR)[key];
    const [a, b] = PADX[side], y = yr(r);
    const g = el('g', info ? { class: 'pad', tabindex: 0, role: 'button', 'data-pad': side + r, 'aria-label': 'pole ' + RL[r - 1] + ' ' + PADTXT[side][key] } : {}, L.pads);
    const col = info ? (NET[info[0]] || [, '#ccc'])[1] : null;
    el('rect', { x: a, y: y - .82, width: b - a, height: 1.64, rx: .82, fill: info ? col : '#b7bab2', opacity: info ? 1 : .35, stroke: info ? '#0b0d0c' : 'none', 'stroke-width': .2 }, g);
    if (!info) continue;
    padG[side + r] = g;
    const hx = side === 'L' ? xc(1) : xc(31);
    el('line', { x1: side === 'L' ? b : a, y1: y, x2: hx, y2: y, stroke: '#dfe3da', 'stroke-width': .35 }, g);
    const tx = side === 'L' ? -1.0 : 91.0;
    txt(g, tx, y + .45, PADTXT[side][key], 1.35, 'var(--fg)', side === 'L' ? 'end' : 'start');
    txt(g, side === 'L' ? -19.5 : 108.5, y + .45, RL[r - 1], 1.1, 'var(--muted)', 'middle', { 'font-weight': 600 });
    el('title', {}, g).textContent = 'Pole ' + RL[r - 1] + ' (' + (side === 'L' ? 'lewa' : 'prawa') + ') — ' + info[1] + '. Mostek do otworu ' + hole(side === 'L' ? 1 : 31, r) + '.';
  }
});
// klamry grup po lewej
const brace = (r0, r1, t, side) => { const x = side === 'L' ? -21.6 : 110.6, y0 = yr(r0) - .9, y1 = yr(r1) + .9;
  el('path', { d: side === 'L' ? `M${x + .6} ${y0} h-.6 V${y1} h.6` : `M${x - .6} ${y0} h.6 V${y1} h-.6`, fill: 'none', stroke: 'var(--muted)', 'stroke-width': .2 }, L.zones);
  txt(L.zones, side === 'L' ? x - .8 : x + .8, (y0 + y1) / 2 + .4, t, 1.1, 'var(--muted)', 'middle', { transform: `rotate(-90 ${side === 'L' ? x - .8 : x + .8} ${(y0 + y1) / 2 + .4})` });
};
brace(2, 7, 'pulpit', 'L'); brace(9, 13, 'przeloty', 'L'); brace(15, 19, 'kabel CAN', 'L'); brace(21, 22, 'aku', 'L');
brace(9, 13, 'przeloty', 'R'); brace(15, 19, 'kabel CAN', 'R');

// ---------- połączenia (drzewo najkrótszych odcinków) ----------
const netG = {};
Object.entries(D.nets).forEach(([n, [grp, pts]]) => {
  const [, color, layer] = NET[n] || [n, '#ccc', grp];
  const g = el('g', { class: 'net', 'data-net': n }, NETG[layer]);
  netG[n] = g;
  el('title', {}, g).textContent = (NET[n] || [n])[0];
  const xy = pts.map(ptXY);
  const width = { pow: .5, gnd: .4, can: .55, pass: .7, sig: .24, rel: .34 }[layer];
  const seg = (A, B) => {
    if (layer !== 'sig') el('line', { x1: A[0], y1: A[1], x2: B[0], y2: B[1], stroke: '#0b0d0c', 'stroke-width': width + .35, 'stroke-linecap': 'round', opacity: .55 }, g);
    el('line', { x1: A[0], y1: A[1], x2: B[0], y2: B[1], stroke: color, 'stroke-width': width, 'stroke-linecap': 'round', 'stroke-dasharray': layer === 'sig' ? '1.1 .55' : (n === 'TERM' ? '.9 .5' : '') }, g);
  };
  if (layer === 'pass') {
    const A = xy[0], B = xy[1];
    const path = 'M' + [A, ...D.routes[n].map(([c, r]) => [xc(c), yr(r)]), B].map(p => p.join(' ')).join(' L');
    el('path', { d: path, fill: 'none', stroke: '#0b0d0c', 'stroke-width': 1.05, opacity: .35, 'stroke-dasharray': '2.2 .7' }, g);
    el('path', { d: path, fill: 'none', stroke: color, 'stroke-width': .7, 'stroke-linejoin': 'round', 'stroke-dasharray': '2.2 .7' }, g);
    if (xy[2]) seg(A, xy[2]);
  } else if (WIRES.some(w => w.net === n)) {
    WIRES.filter(w => w.net === n).forEach(w => {
      const p = [w.a, ...(w.via || []), w.b].map(ptXY);
      for (let i = 1; i < p.length; i++) seg(p[i - 1], p[i]);
    });
  } else {
    const inT = [0], rest = xy.map((_, i) => i).slice(1);
    while (rest.length) {
      let best = null;
      inT.forEach(i => rest.forEach(j => { const d = Math.hypot(xy[i][0] - xy[j][0], xy[i][1] - xy[j][1]); if (!best || d < best[0]) best = [d, i, j]; }));
      seg(xy[best[1]], xy[best[2]]); inT.push(best[2]); rest.splice(rest.indexOf(best[2]), 1);
    }
  }
  xy.forEach(([x, y]) => el('circle', { cx: x, cy: y, r: .42, fill: color, stroke: '#0b0d0c', 'stroke-width': .1 }, g));
});

// kolejność rysowania: zdjęcie, płytka, strefy, sieci pod elementami? -> elementy, potem sieci, potem pola i opisy
[L.foto, L.board, L.zones, L.parts, L.gnd, L.pow, L.can, L.pass, L.rel, L.sig, L.pads, L.lbl].forEach(g => svg.appendChild(g));

// ---------- przełączniki ----------
const bind = (id, layers, on) => document.getElementById(id).addEventListener('change', e => { layers.forEach(g => g.style.display = e.target.checked ? '' : 'none'); if (on) on(e.target.checked); });
bind('l-foto', [L.foto], v => { L.board.style.display = v ? 'none' : ''; L.parts.style.opacity = v ? .82 : 1; });
bind('l-pow', [L.pow]); bind('l-gnd', [L.gnd]); bind('l-can', [L.can]); bind('l-pass', [L.pass]); bind('l-sig', [L.sig]); bind('l-rel', [L.rel]); bind('l-lbl', [L.lbl]);

// ---------- wybór elementu ----------
const info = document.getElementById('info');
const esc = s => String(s).replace(/[&<>]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;' }[c]));
let sel = null;
function clearSel() { svg.classList.remove('hl'); svg.querySelectorAll('.on').forEach(x => x.classList.remove('on')); sel = null; }
function select(kind, id) {
  clearSel();
  sel = kind + ':' + id; svg.classList.add('hl');
  let nets = new Set(), html = '';
  if (kind === 'part') {
    const p = D.parts.find(z => z.ref === id); partG[id].classList.add('on');
    p.pins.forEach(([c, r]) => (holeNet[c + ',' + r] || []).forEach(n => nets.add(n)));
    Object.entries(D.nets).forEach(([n, [, pts]]) => pts.forEach(q => { if (q[0] === id) nets.add(n); }));
    const pins = p.pins.map(([c, r, n]) => { const nn = [...new Set((holeNet[c + ',' + r] || []).map(k => (NET[k] || [k])[0]))].join(', '); return `<span>${esc(n)} → <b>${hole(c, r)}</b>${nn ? ' · ' + esc(nn) : (p.ref === 'ESP' ? '' : ' · wolny')}</span>`; })
      .filter((s, i) => p.ref !== 'ESP' || (holeNet[p.pins[i][0] + ',' + p.pins[i][1]] || []).length);
    html = `<h3>${esc(p.ref)}<span class="val">${esc(p.label || '')}${p.side === 'bottom' ? ' · od spodu' : ''}</span></h3><p>${esc(DESC[p.ref] || '')}</p><div class="pins">${pins.join('')}</div>`;
  } else {
    const side = id[0], r = +id.slice(1), key = D.rows[r - 1], inf = (side === 'L' ? D.padsL : D.padsR)[key];
    padG[id].classList.add('on'); nets.add(inf[0]);
    const n = D.nets[inf[0]][1].filter(q => !(q[0] === side && q[1] === r)).map(q => q[0] === 'L' || q[0] === 'R' ? `pole ${RL[q[1] - 1]} ${q[0] === 'L' ? 'lewe' : 'prawe'}` : (typeof q[0] === 'string' ? q[0] + ' Rs' : whoAt(q[0], q[1])));
    html = `<h3>Pole ${RL[r - 1]}<span class="val">${side === 'L' ? 'lewa krawędź' : 'prawa krawędź'}</span></h3><p>${esc(inf[1])}. Mostek do otworu <b>${hole(side === 'L' ? 1 : 31, r)}</b>.</p><div class="pins">${n.map(s => `<span>${esc(s)}</span>`).join('')}</div>`;
  }
  nets.forEach(n => { netG[n] && netG[n].classList.add('on'); });
  D.parts.forEach(p => { if (p.pins.some(([c, r]) => (holeNet[c + ',' + r] || []).some(n => nets.has(n))) ) partG[p.ref].classList.add('on'); });
  Object.entries(padG).forEach(([k, g]) => { const s = k[0], r = +k.slice(1), inf = (s === 'L' ? D.padsL : D.padsR)[D.rows[r - 1]]; if (nets.has(inf[0])) g.classList.add('on'); });
  if (kind === 'part') partG[id].classList.add('on');
  info.innerHTML = html;
}
function whoAt(c, r) { for (const p of D.parts) for (const [cc, rr, n] of p.pins) if (cc === c && rr === r) return `${p.ref}.${n} (${hole(c, r)})`; return hole(c, r); }
svg.addEventListener('click', e => {
  const pt = e.target.closest('.part'), pd = e.target.closest('.pad');
  const k = pt ? 'part:' + pt.dataset.ref : pd ? 'pad:' + pd.dataset.pad : null;
  if (!k || k === sel) { clearSel(); info.innerHTML = '<h3>Nic nie wybrano</h3><p class="hint">Kliknij moduł, element albo pole krawędziowe.</p>'; return; }
  pt ? select('part', pt.dataset.ref) : select('pad', pd.dataset.pad);
});
svg.addEventListener('keydown', e => { if ((e.key === 'Enter' || e.key === ' ') && (e.target.closest('.part') || e.target.closest('.pad'))) { e.preventDefault(); e.target.dispatchEvent(new MouseEvent('click', { bubbles: true })); } });

// ---------- tabele ----------
const padTable = (side, tbl) => {
  const src = side === 'L' ? D.padsL : D.padsR;
  let rows = '<tr><th>Pole</th><th>Kabel</th><th>Na płytce</th></tr>', last = null;
  Object.keys(src).sort((a, b) => D.rows.indexOf(a) - D.rows.indexOf(b)).forEach(k => {
    const r = D.rows.indexOf(k) + 1, [net, desc] = src[k];
    if (last !== null && r - last > 1) rows += `<tr class="gap"><td class="k">${RL.slice(last, r - 1).join(', ')}</td><td colspan="2">wolne</td></tr>`;
    const to = D.nets[net][1].filter(q => !(q[0] === side && q[1] === r) && !(q[0] === 'L' || q[0] === 'R')).map(q => typeof q[0] === 'string' ? q[0] + ' Rs' : whoAt(q[0], q[1]).split(' ')[0]);
    const other = D.nets[net][1].some(q => (q[0] === 'L' || q[0] === 'R') && q[0] !== side) ? (side === 'L' ? '→ prawe pole ' : '← lewe pole ') + RL[r - 1] : '';
    rows += `<tr><td class="k"><span class="dot" style="background:${(NET[net] || [, '#ccc'])[1]}"></span>${RL[r - 1]}</td><td>${esc(desc)}</td><td class="m">${esc(net === 'GND' ? 'szyna masy' : [other, ...to.slice(0, 3)].filter(Boolean).join(', '))}</td></tr>`;
    last = r;
  });
  tbl.innerHTML = rows;
};
padTable('L', document.getElementById('tL')); padTable('R', document.getElementById('tR'));
const ORDER = ['ESP', 'SD', 'U1', 'U2', 'K1', 'K2', 'PS', 'D1', 'D2', 'C1', 'F1', 'R1', 'R2', 'Z1', 'C2', 'R3', 'R4', 'C3', 'R5', 'R6', 'R7', 'R8', 'C4', 'R9', 'Q1', 'R10', 'R11', 'D3', 'D4', 'C5', 'C6', 'Q2', 'R13', 'Q3', 'R12'];
document.getElementById('bom').innerHTML = '<tr><th>Ozn.</th><th>Element</th><th>Otwory</th><th>Do czego</th></tr>' + ORDER.map(ref => {
  const p = D.parts.find(z => z.ref === ref);
  const holes = ['ESP', 'SD', 'U1', 'U2', 'K1', 'K2'].includes(ref)
    ? hole(Math.min(...p.pins.map(q => q[0])), Math.min(...p.pins.map(q => q[1]))) + ' … ' + hole(Math.max(...p.pins.map(q => q[0])), Math.max(...p.pins.map(q => q[1])))
    : p.pins.map(([c, r]) => hole(c, r)).join(' – ');
  const what = SHORT[ref] || (DESC[ref] || '').split(/(?<=\.)\s/)[0];
  return `<tr><td class="k">${ref}</td><td>${esc(p.label)}${p.sub ? ' <span class="hint">' + esc(p.sub) + '</span>' : ''}${p.side === 'bottom' ? ' <span class="hint">· spód</span>' : ''}</td><td class="m">${holes}</td><td>${esc(what)}</td></tr>`;
}).join('');
