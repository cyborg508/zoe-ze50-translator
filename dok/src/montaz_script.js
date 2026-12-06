const D = __LAYOUT__;
const K = __STEPS__;
const NS = 'http://www.w3.org/2000/svg';
const svg = document.getElementById('svg');
const el = (tag, attrs, parent) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); (parent || svg).appendChild(e); return e; };
const txt = (p, x, y, s, size, fill, anchor = 'middle', extra = {}) => { const t = el('text', Object.assign({ x, y, 'font-size': size, fill, 'text-anchor': anchor }, extra), p); t.textContent = s; return t; };
const esc = s => String(s).replace(/[&<>]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;' }[c]));
const md = s => esc(s).replace(/`([^`]+)`/g, '<code>$1</code>');
const P = 2.54, xc = c => 6.9 + (c - 1) * P, yr = r => 3.25 + (r - 1) * P;
// Litery rzędów wg nadruku usera (rzędy odwrócone, 20.11.2026); D.rows zostaje kluczem projektu.
const RL = D.rows.map(c => String.fromCharCode(155 - c.charCodeAt(0)));
const hn = (c, r) => D.cols[c - 1].replace("'", '′') + '·' + RL[r - 1];
const PARTS = Object.fromEntries(D.parts.map(p => [p.ref, p]));
const STEPS = K.steps, N = STEPS.length, STAGE = Object.fromEntries(K.stages.map(s => [s.key, s]));
const mountIdx = {}; STEPS.forEach((s, i) => { if (s.kind === 'mount') mountIdx[s.part] = i; });

// ---------- stan ----------
const LS = 'zoe-montaz-v1';
let state = { done: new Set(), cur: 0 };
try { const j = JSON.parse(localStorage.getItem(LS) || 'null'); if (j) { state.done = new Set(j.done || []); const i = STEPS.findIndex(s => s.id === j.at); if (i >= 0) state.cur = i; } } catch (e) {}
let ref = null, writing = false, dirty = false, remoteOK = false;
const savedEl = document.getElementById('saved');
function persist() {
  const body = { done: [...state.done], at: STEPS[state.cur].id, n: STEPS[state.cur].n, updated: new Date().toISOString() };
  try { localStorage.setItem(LS, JSON.stringify(body)); } catch (e) {}
  if (!ref) return;
  if (writing) { dirty = true; return; }
  writing = true;
  ref.set(body).then(() => { savedEl.textContent = 'Postęp zapisany na koncie — widzę, na którym kroku jesteś.'; })
    .catch(() => { savedEl.textContent = 'Nie udało się zapisać postępu na koncie; zostaje w tej przeglądarce.'; })
    .finally(() => { writing = false; if (dirty) { dirty = false; persist(); } });
}
savedEl.textContent = 'Postęp zapisuje się w tej przeglądarce.';
(async () => {
  try {
    const db = window.claude && window.claude.use ? await window.claude.use('db') : null;
    if (!db) return;
    ref = db.doc('postep/montaz');
    const timer = setTimeout(() => { if (!remoteOK) savedEl.textContent = 'Nie mogę jeszcze odczytać postępu z konta; zapisuję w tej przeglądarce.'; }, 10000);
    ref.onSnapshot(snap => {
      if (!snap.metadata.fromCache) { remoteOK = true; clearTimeout(timer); savedEl.textContent = 'Postęp zapisany na koncie — widzę, na którym kroku jesteś.'; }
      if (!snap.exists || snap.metadata.hasPendingWrites) return;
      const d = snap.data(); const i = STEPS.findIndex(s => s.id === d.at);
      state.done = new Set(d.done || []); if (i >= 0) state.cur = i; render();
    }, () => { clearTimeout(timer); ref = null; savedEl.textContent = 'Postęp zapisuje się w tej przeglądarce.'; });
  } catch (e) {}
})();

// ---------- rysunek ----------
const KCOL = { module: '#22282e', relay: '#26282a', res: '#d8c095', diode: '#2a2b2d', cap: '#e3b64a', elko: '#283651', ptc: '#d9a52a', to92: '#202224' };
const MODC = { ESP: '#1b1f25', SD: '#22344d', U1: '#33294a', U2: '#33294a', PS: '#203f73' };
const WCOL = { most: '#d8dcd4', kynar: '#6cc4ff', para: '#45c46a', w025: '#f19a3e', w05: '#b58cff', goly: '#e8ebe4', noga: '#d8dcd4', cable: '#ff8ad8' };
const WW = { most: .45, kynar: .3, para: .4, w025: .5, w05: .7, goly: .55, noga: .45, cable: 1.2 };
const views = {};
function staticBoard(mir) {
  const X = x => mir ? 90 - x : x;
  const g = el('g', {});
  el('rect', { x: 0, y: 0, width: 90, height: 70, rx: 1.4, fill: mir ? '#1b4a31' : '#1f5a3a', stroke: '#123824', 'stroke-width': .4 }, g);
  for (let c = 1; c <= 31; c++) for (let r = 1; r <= 26; r++) {
    el('circle', { cx: X(xc(c)), cy: yr(r), r: .74, fill: '#a9ada3', opacity: .45 }, g);
    el('circle', { cx: X(xc(c)), cy: yr(r), r: .34, fill: '#123824' }, g);
  }
  [[3.2, 2.7], [86.8, 2.7], [3.2, 67.3], [86.8, 67.3]].forEach(([x, y]) => el('circle', { cx: X(x), cy: y, r: 1.5, fill: '#0e1511' }, g));
  D.cols.forEach((s, i) => txt(g, X(xc(i + 1)), 1.6, s.replace("'", ''), 1.15, '#a3d4b4'));
  RL.forEach((s, i) => txt(g, X(84.95), yr(i + 1) + .4, s, 1.15, '#a3d4b4'));
  ['L', 'R'].forEach(side => { for (let r = 2; r <= 25; r++) { const [a, b] = side === 'L' ? [0.8, 4.4] : [85.6, 89.2];
    el('rect', { x: Math.min(X(a), X(b)), y: yr(r) - .82, width: 3.6, height: 1.64, rx: .82, fill: '#c3c6bd', opacity: .55 }, g); } });
  D.posts.forEach(([c, r]) => { el('circle', { cx: X(xc(c)), cy: yr(r), r: 1.75, fill: '#0e1511', stroke: '#ffd36b', 'stroke-width': .3 }, g); });
  txt(g, X(14), -2.6, 'strona auta', 1.9, 'var(--muted)', 'middle', { 'font-weight': 600 });
  txt(g, X(76), -2.6, 'strona pakietu', 1.9, 'var(--muted)', 'middle', { 'font-weight': 600 });
  txt(g, 45, -2.6, mir ? 'WIDOK OD SPODU (lustro)' : 'WIDOK Z GÓRY', 2.0, mir ? '#b58cff' : 'var(--accent)', 'middle', { 'font-weight': 700 });
  txt(g, 45, 74.2, 'dolna krawędź: ściana z dławikami', 1.6, 'var(--muted)');
  return g;
}
views.top = staticBoard(false); views.bottom = staticBoard(true);
const dyn = el('g', {});
function ptXY(q, X) {
  if (q[0] === 'L' || q[0] === 'R') return [X(q[0] === 'L' ? 2.6 : 87.4), yr(q[1])];
  if (typeof q[0] === 'string') { const c = PARTS[q[0]].extra.chip; return [X(c[2] - .7), c[1] + .7]; }
  return [X(xc(q[0])), yr(q[1])];
}
function drawPart(p, mode, mir, X) {
  // mode: 'done' | 'cur' | 'future'
  const [x0, y0, x1, y1] = p.body, bx = Math.min(X(x0), X(x1)), w = x1 - x0, h = y1 - y0;
  const other = (p.side === 'bottom') !== mir;
  const g = el('g', {}, dyn);
  if (mode === 'future') { el('rect', { x: bx, y: y0, width: w, height: h, rx: .6, fill: 'none', stroke: '#6b7a70', 'stroke-width': .2, 'stroke-dasharray': '.7 .5', opacity: .7 }, g); return; }
  const fill = mode === 'cur' ? '#ffc64a' : (MODC[p.ref] || KCOL[p.kind] || '#999');
  const op = mode === 'cur' ? .95 : (other ? .28 : .92);
  if (p.kind === 'elko') el('circle', { cx: (X(x0) + X(x1)) / 2, cy: (y0 + y1) / 2, r: w / 2, fill, opacity: op, stroke: '#0c0d0c', 'stroke-width': .2 }, g);
  else el('rect', { x: bx, y: y0, width: w, height: h, rx: Math.min(.8, Math.min(w, h) / 2.2), fill, opacity: op, stroke: mode === 'cur' ? '#7a5200' : '#0c0d0c', 'stroke-width': mode === 'cur' ? .35 : .2 }, g);
  if (p.kind === 'module' || p.kind === 'relay') txt(g, (X(x0) + X(x1)) / 2, (y0 + y1) / 2 + .7, p.ref, Math.min(2.4, w / 3.2), mode === 'cur' ? '#2b1d00' : '#f1f3ef', 'middle', { 'font-weight': 700, opacity: other && mode !== 'cur' ? .5 : 1 });
  else if (!other || mode === 'cur') txt(g, (X(x0) + X(x1)) / 2, y0 - .45, p.ref, 1.05, mode === 'cur' ? '#ffc64a' : '#e6ebe5', 'middle', { 'font-weight': 600 });
  if (mode === 'done' && !other) p.pins.forEach(([c, r]) => el('circle', { cx: X(xc(c)), cy: yr(r), r: .5, fill: '#d8c27a' }, g));
}
function drawWire(w, mode, mir, X) {
  const g = el('g', {}, dyn);
  if (w.t === 'cable') {
    const [x, y] = ptXY(w.a, X), out = (w.a[0] === 'L') !== mir ? -1 : 1;
    el('line', { x1: x, y1: y, x2: x + out * 6, y2: y, stroke: mode === 'cur' ? '#ffc64a' : '#c8ccc4', 'stroke-width': mode === 'cur' ? 1.3 : .9, 'stroke-linecap': 'round' }, g);
    return;
  }
  const pts = [w.a, ...(w.via || []), w.b].map(q => ptXY(q, X).join(',')).join(' ');
  const color = mode === 'cur' ? '#ffc64a' : WCOL[w.t];
  const bottomWire = w.t !== 'most' || (w.a[0] !== 'L' && w.a[0] !== 'R');
  const op = mode === 'cur' ? 1 : (bottomWire && !mir ? .3 : .85);
  if (mode === 'cur') el('polyline', { points: pts, fill: 'none', stroke: '#3a2a00', 'stroke-width': WW[w.t] + .9, 'stroke-linecap': 'round', 'stroke-linejoin': 'round', opacity: .8 }, g);
  el('polyline', { points: pts, fill: 'none', 'stroke-linejoin': 'round', stroke: color, 'stroke-width': mode === 'cur' ? WW[w.t] + .35 : WW[w.t], 'stroke-linecap': 'round', opacity: op, 'stroke-dasharray': w.t === 'para' ? '1 .4' : '' }, g);
}
function render() {
  const i = state.cur, s = STEPS[i], mir = s.side === 'bottom', X = x => mir ? 90 - x : x;
  views.top.style.display = mir ? 'none' : ''; views.bottom.style.display = mir ? '' : 'none';
  dyn.replaceChildren();
  svg.appendChild(dyn);
  // przyszłe elementy (obrys), zrobione, bieżący
  D.parts.forEach(p => { const m = mountIdx[p.ref]; if (m === undefined) return; if (m > i) drawPart(p, 'future', mir, X); });
  STEPS.slice(0, i).forEach(t => { if (t.wire) drawWire(t.wire, 'done', mir, X); });
  D.parts.forEach(p => { const m = mountIdx[p.ref]; if (m !== undefined && m < i) drawPart(p, 'done', mir, X); });
  if (s.kind === 'mount') drawPart(PARTS[s.part], 'cur', mir, X);
  if (s.wire) drawWire(s.wire, 'cur', mir, X);
  const pads = s.wire ? [s.wire.a, s.wire.b].filter(q => q[0] === 'L' || q[0] === 'R') : [];
  pads.forEach(q => { const [x, y] = ptXY(q, X); el('rect', { class: 'pulse', x: x - 2.2, y: y - 1.25, width: 4.4, height: 2.5, rx: 1.25, fill: 'none', stroke: '#ffc64a', 'stroke-width': .45 }, dyn); });
  s.holes.forEach(([c, r]) => {
    el('circle', { class: 'pulse', cx: X(xc(c)), cy: yr(r), r: 1.55, fill: 'none', stroke: '#ffc64a', 'stroke-width': .5 }, dyn);
    txt(dyn, X(xc(c)) + 1.9, yr(r) - 1.2, hn(c, r), 1.5, '#ffe29a', 'start', { 'font-weight': 700, stroke: '#0e1511', 'stroke-width': .35, 'paint-order': 'stroke' });
  });
  renderCard(); renderList();
  document.getElementById('bar').style.width = (100 * state.done.size / N).toFixed(1) + '%';
  document.getElementById('meta').innerHTML = `<span>Krok <b>${s.n}</b> z ${N}</span><span>zrobione <b>${state.done.size}</b></span><span>etap <b>${s.stage}</b> · ${esc(STAGE[s.stage].title)}</span>`;
}
function renderCard() {
  const i = state.cur, s = STEPS[i], stg = STAGE[s.stage];
  const firstOfStage = STEPS.findIndex(t => t.stage === s.stage) === i;
  const side = s.side === 'bottom' ? '<span class="badge bottom">od spodu · widok lustrzany</span>' : s.side === 'top' ? '<span class="badge top">od góry</span>' : '';
  const ph = s.photo ? '<span class="badge photo">zdjęcie</span>' : '';
  const v12 = ['E7', 'E8', 'E9', 'E10', 'E11'].includes(s.stage) ? '<span class="badge v12">potrzebne 12 V</span>' : '';
  let pins = '';
  if (s.kind === 'mount') {
    const p = PARTS[s.part];
    pins = `<div class="holes">${p.pins.map(([c, r, n]) => `${esc(n)} → <b>${hn(c, r)}</b>`).join(' · ')}</div>`;
  } else if (s.holes.length) pins = `<div class="holes">Otwory: ${s.holes.map(([c, r]) => `<b>${hn(c, r)}</b>`).join(', ')}</div>`;
  const intro = firstOfStage ? `<p class="text" style="color:var(--muted);font-size:15px">${md(stg.intro)}${stg.need ? ' Przygotuj: ' + esc(stg.need) + '.' : ''}</p>` : '';
  const done = state.done.has(s.id);
  document.getElementById('card').innerHTML = `
    <div class="eyebrow">Etap ${s.stage} · ${esc(stg.title)} · krok ${s.n} z ${N} · ${s.id}</div>
    <h2>${md(s.title)}</h2>
    ${intro}
    <div class="badges">${side}${ph}${v12}</div>
    <p class="text">${md(s.text)}</p>
    ${pins}
    ${s.check ? `<div class="chk"><b>Sprawdź</b>${md(s.check)}</div>` : ''}
    ${s.photo ? '<div class="ph"><b>Zdjęcie:</b> zrób zdjęcie (z góry i od spodu, jeśli lutowałeś od spodu), wyślij przez Nextcloud i czekaj na OK, zanim pójdziesz dalej.</div>' : ''}
    <div class="nav">
      <button id="bPrev" ${i === 0 ? 'disabled' : ''}>◀ Wstecz</button>
      <button id="bDone" class="primary">${done ? 'Zrobione ✓ — dalej ▶' : 'Zrobione — dalej ▶'}</button>
      <button id="bSkip" ${i === N - 1 ? 'disabled' : ''}>Dalej bez odhaczania</button>
    </div>`;
  document.getElementById('bPrev').onclick = () => go(i - 1);
  document.getElementById('bSkip').onclick = () => go(i + 1);
  document.getElementById('bDone').onclick = () => { state.done.add(s.id); go(Math.min(i + 1, N - 1), true); };
}
let openStage = null;
function renderList() {
  const box = document.getElementById('stages'), curStage = STEPS[state.cur].stage;
  const open = new Set([...box.querySelectorAll('details[open]')].map(d => d.dataset.k));
  if (openStage !== curStage) { open.add(curStage); openStage = curStage; }
  box.innerHTML = K.stages.map(st => {
    const items = STEPS.map((s, i) => [s, i]).filter(([s]) => s.stage === st.key);
    const nd = items.filter(([s]) => state.done.has(s.id)).length;
    return `<details class="stage" data-k="${st.key}" ${open.has(st.key) ? 'open' : ''}><summary><span class="sk">${st.key}</span><span class="st">${esc(st.title)}</span><span class="sc">${nd}/${items.length}</span></summary>
      <p class="sintro">${md(st.intro)}</p>${st.need ? `<p class="sneed">Przygotuj: ${esc(st.need)}</p>` : ''}
      <ol class="steps">${items.map(([s, i]) => `<li class="${i === state.cur ? 'cur' : ''} ${state.done.has(s.id) ? 'done' : ''}"><button data-i="${i}"><span class="n">${s.n}</span><span class="d">${state.done.has(s.id) ? '✓' : ''}</span><span class="t">${md(s.title)}</span><span class="p">${s.photo ? 'ZDJ' : ''}</span></button></li>`).join('')}</ol></details>`;
  }).join('');
  box.querySelectorAll('button[data-i]').forEach(b => b.onclick = () => { go(+b.dataset.i); window.scrollTo({ top: 0, behavior: 'smooth' }); });
}
function go(i, fromDone) {
  state.cur = Math.max(0, Math.min(N - 1, i)); render(); persist();
  if (fromDone && window.innerWidth <= 980) window.scrollTo({ top: 0, behavior: 'smooth' });
}
document.addEventListener('keydown', e => { if (e.target.closest('input,textarea')) return; if (e.key === 'ArrowRight') go(state.cur + 1); if (e.key === 'ArrowLeft') go(state.cur - 1); });
render();
