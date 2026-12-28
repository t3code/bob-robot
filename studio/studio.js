const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
const css = n => getComputedStyle(document.documentElement).getPropertyValue(n).trim();
const C = { hud: css('--color-hud'), dim: css('--color-text-muted'), line: css('--color-line'), active: css('--color-active'), text: css('--text'), muted: css('--muted') };
const HUD = [.45, 1, .85], GREY = [.55, .68, .66], ORANGE = [1, .54, .12];
const LEG_NAMES = ['vorn links', 'vorn rechts', 'hinten links', 'hinten rechts'], PARTS = { stand: 'Stand', vor: 'vorwärts', halt: 'anhalten', dreh: 'drehen', halt2: 'anhalten', 'zurück': 'rückwärts', halt3: 'anhalten' };
const num = (v, d = 0) => v.toLocaleString('de-DE', { minimumFractionDigits: d, maximumFractionDigits: d });
const S = { items: {}, history: [], dots: [], params: {}, course: [], weights: {}, locked: {}, view: 'compare', t: 0, speed: 1, playing: true, live: [], stick: [0, 0], which: 'best', mood: 'curious' };
let ws;
const send = d => { if (ws?.readyState === 1) ws.send(JSON.stringify(d)); };

// ---- Verbindung ----
function connect() {
  ws = new WebSocket(`ws://${location.host}/ws`);
  ws.onclose = () => { $('#state').textContent = 'Keine Verbindung zum Studio. Läuft der Server noch?'; $('#run').disabled = true; setTimeout(connect, 1500); };
  ws.onmessage = e => { const d = JSON.parse(e.data); (on[d.t] || (() => {}))(d); };
}
const on = {
  hello(d) {
    Object.assign(S, { params: d.params, course: d.course, history: d.history, n: d.n, runs: d.runs });
    $('#goals').replaceChildren(...Object.entries(d.goals).map(([k, label]) => {
      const input = el('input', { type: 'range', min: 0, max: 3, step: .05, id: 'g-' + k });
      input.onchange = () => send({ c: 'weights', v: { [k]: +input.value } });
      return el('div', { className: 'goal' }, el('label', { htmlFor: 'g-' + k, textContent: label }), input, el('b', { id: 'm-' + k }));
    }));
    buildParams(); $('#talk').replaceChildren(); d.chat.forEach(chat); saved(d.saved); $('#run').disabled = $('#tour').disabled = false; status(); charts();
  },
  status(d) {
    Object.assign(S, { tour: d.tour, running: d.running, finished: d.finished, weights: d.weights, locked: d.locked });
    for (const [k, v] of Object.entries(d.weights)) if ($('#g-' + k)) $('#g-' + k).value = v;
    $('#tour').textContent = d.tour ? 'Durchlauf abbrechen' : 'Großer Durchlauf'; $('#run').hidden = !!d.tour; $('#run').textContent = d.running ? 'Suche anhalten' : 'Suche starten'; showParams(); status();
  },
  gen(d) { S.n = d.n; S.runs = d.runs; S.history.push(d.h); S.dots = d.dots; status(); charts(); },
  rescored(d) { S.history = d.history; charts(); },
  best: d => item('best', d), today: d => item('today', d),
  manual(d) { item('manual', d); $('[data-view=manual]').hidden = false; $('#adopt').disabled = false; if (S.view !== 'manual' && (S.editing || d.show)) view('manual'); S.editing = false; showParams(); },
  duel(d) { S.duel = d.items; S.t = 0; if (S.view === 'duel') overlay(); },
  live(d) { S.live.push(d.f); if (S.live.length > 160) S.live.shift(); S.liveSpeed = d.speed; },
  chat: d => chat(d.entry), log: d => chat({ who: 'log', text: d.text }), saved: d => saved(d.names),
};
function item(name, d) { S.items[name] = { ...S.items[name], ...d.item }; numbers(); if (name === 'best') showParams(); status(); }
function status() {
  const b = S.items.best; if (!b) return;
  $('#state').textContent = `${S.tour ? S.tour : S.finished ? 'Fertig' : S.running ? 'Sucht' : 'Angehalten'} · Runde ${num(S.n || 0)} · ${num(S.runs || 0)} Läufe simuliert · Note ${num(b.score, 1)} (bisher ${num(S.items.today.score, 1)})`;
}
$('#tour').onclick = () => { if (S.tour || confirm('Rund 13 Minuten rechnen? Ziele und bester Gang werden dabei neu gesetzt. Speichere vorher, was du behalten willst.')) send({ c: 'tour' }); };
$('#run').onclick = () => send({ c: 'run', on: !S.running });

// ---- Zahlen ----
const ROWS = [['Tempo vorwärts', 'speed', 'mm/s', 0], ['Drehen', 'turn', '°/s', 0], ['Tempo schwankt um', 'ripple', '%', 0, 100], ['Wackeln vorwärts', 'wobble', '°', 1], ['Wackeln rückwärts', 'wobble_back', '°', 1], ['Wackeln beim Drehen', 'wobble_turn', '°', 1], ['Nicken beim Start und Stopp', 'stop_tilt', '°', 1],
  ['Rutschen je Meter', 'slip', 'mm', 0], ['Kursabweichung', 'drift', '°', 1], ['Schnellster Servo', 'overspeed', '°/s', 0], ['Energiebedarf (relativ)', 'cost', '', 2]];
function numbers() {
  const { today, best } = S.items; if (!today || !best) return;
  $('#numbers').replaceChildren(...ROWS.map(([label, key, unit, digits, factor = 1]) => el('tr', {}, el('td', { textContent: label }),
    ...[today, best].map(i => el('td', { textContent: num((i.metrics[key] ?? 0) * factor, digits) + (unit ? ' ' + unit : '') })))));
  for (const k of Object.keys(best.goals)) if ($('#m-' + k)) $('#m-' + k).textContent = `${num(today.goals[k] * 100)} → ${num(best.goals[k] * 100)}`;
}

// ---- Parameter ----
function buildParams() {
  let group = ''; const out = [];
  for (const [k, [, low, high, unit, g, label]] of Object.entries(S.params)) {
    if (g !== group) out.push(el('h2', { textContent: group = g }));
    const input = el('input', { type: 'range', min: low, max: high, step: (high - low) / 200, id: 'p-' + k }), value = el('output', { id: 'o-' + k }), lock = el('button', { id: 'l-' + k, textContent: '🔓' });
    input.oninput = () => { value.textContent = num(+input.value, high > 10 ? 1 : 2) + unit; };
    input.onchange = () => { S.editing = true; send({ c: 'manual', v: { [k]: +input.value } }); };
    lock.onclick = () => send({ c: 'lock', name: k, value: k in S.locked ? null : +input.value });
    out.push(el('div', { className: 'param' }, el('label', { htmlFor: 'p-' + k, textContent: label }), value, input, lock));
  }
  $('#params').replaceChildren(...out); showParams();
}
function showParams() {
  const source = S.view === 'manual' && S.items.manual || S.items.best; if (!source) return;
  for (const [k, [, , high, unit]] of Object.entries(S.params)) {
    const input = $('#p-' + k); if (!input) return;
    if (document.activeElement !== input) input.value = source.params[k];
    $('#o-' + k).textContent = num(+input.value, high > 10 ? 1 : 2) + unit;
    const fixed = k in S.locked, lock = $('#l-' + k);
    lock.textContent = fixed ? '🔒' : '🔓'; lock.setAttribute('aria-pressed', fixed); lock.setAttribute('aria-label', fixed ? 'Wert freigeben' : 'Wert festhalten');
  }
}
$('#adopt').onclick = () => send({ c: 'adopt' });
$('#reset').onclick = () => { if (confirm('Suche, Ziele und Schlösser zurücksetzen? Gespeichertes bleibt.')) send({ c: 'reset' }); };
$('#save').onclick = () => { send({ c: 'save', name: $('#name').value || 'Ohne Namen', which: S.view === 'manual' ? 'manual' : 'best' }); $('#name').value = ''; };
const saved = names => { S.saved = names; $('#saved').replaceChildren(...names.map(n => el('button', { textContent: n, onclick: () => send({ c: 'load', name: n }) }))); };

// ---- Chat ----
function chat(e) {
  const who = { du: 'Du', ki: 'Claude' }[e.who];
  $('#talk').append(el('div', { className: e.who }, ...(who ? [el('small', { textContent: `${who} ${e.at || ''}` })] : []), e.text)); $('#talk').scrollTop = 1e9;
}
$('form').onsubmit = e => { e.preventDefault(); const t = $('textarea'); if (t.value.trim()) send({ c: 'chat', text: t.value }); t.value = ''; };
$('textarea').onkeydown = e => { if (e.key === 'Enter' && !e.shiftKey) { e.preventDefault(); $('form').requestSubmit(); } };

// ---- Ansichten ----
function view(name) {
  if (S.view === 'drive' && name !== 'drive') send({ c: 'leave' });
  S.view = name; S.t = 0; S.live = [];
  if (name === 'duel' && !S.duel) send({ c: 'duel' });
  $$('#tabs button').forEach(b => b.setAttribute('aria-pressed', b.dataset.view === name));
  $('#time').hidden = name === 'drive'; overlay(); showParams();
}
$$('#tabs button').forEach(b => { b.onclick = () => view(b.dataset.view); });
function overlay() {
  const o = $('#overlay'); o.replaceChildren();
  if (S.view === 'duel') {
    if (!S.duel) return o.append('Suche zwei passende Gangarten …');
    const pick = i => () => { send({ c: 'decide', i }); S.duel = null; overlay(); };
    o.append(el('button', { textContent: 'A läuft schöner', onclick: pick(0) }), el('button', { textContent: 'Gleich gut', onclick: () => { S.duel = null; overlay(); send({ c: 'duel' }); } }), el('button', { textContent: 'B läuft schöner', onclick: pick(1) }));
  }
  if (S.view === 'drive') {
    const knob = el('i'), pad = el('div', { id: 'pad' }, knob);
    const set = (x, y) => { const l = Math.max(1, Math.hypot(x, y)); S.stick = [-y / l, -x / l]; knob.style.left = 52 + 52 * x / l + 'px'; knob.style.top = 52 + 52 * y / l + 'px'; };
    const move = e => { const r = pad.getBoundingClientRect(); set((e.clientX - r.x - 75) / 60, (e.clientY - r.y - 75) / 60); };
    pad.onpointerdown = e => { pad.setPointerCapture(e.pointerId); move(e); }; pad.onpointermove = e => { if (pad.hasPointerCapture(e.pointerId)) move(e); };
    pad.onpointerup = pad.onpointercancel = () => set(0, 0);
    const pick = el('select', { onchange: () => { S.which = pick.value; S.live = []; } }, ...[['best', 'Neuer Gang'], ['today', 'Bisheriger Gang'], ...(S.items.manual ? [['manual', 'Von Hand']] : [])].map(([value, textContent]) => el('option', { value, textContent, selected: value === S.which })));
    pick.setAttribute('aria-label', 'Gangart');
    const moods = el('select', { onchange: () => { S.mood = moods.value; } }, ...[['off', 'Ohne Charakter'], ['calm', 'Ruhig'], ['curious', 'Neugierig'], ['happy', 'Fröhlich'], ['shy', 'Schüchtern']].map(([value, textContent]) => el('option', { value, textContent, selected: value === S.mood })));
    moods.setAttribute('aria-label', 'Charakter');
    o.append(pad, el('div', {}, pick, ' ', moods, el('p', { className: 'hint', style: 'margin-top:8px', textContent: 'Stick ziehen oder Pfeiltasten' }), el('p', { id: 'speedo' })));
  }
}
const keys = new Set(), typing = e => /INPUT|TEXTAREA|SELECT/.test(e.target.tagName);
addEventListener('keydown', e => { if (S.view === 'drive' && !typing(e) && e.key.startsWith('Arrow')) { keys.add(e.key); e.preventDefault(); } });
addEventListener('keyup', e => keys.delete(e.key)); addEventListener('blur', () => keys.clear());
setInterval(() => {
  if (S.view !== 'drive') return;
  const k = (a, b) => keys.has(a) - keys.has(b), v = keys.size ? k('ArrowUp', 'ArrowDown') : S.stick[0], w = keys.size ? k('ArrowLeft', 'ArrowRight') : S.stick[1];
  send({ c: 'drive', v, w, which: S.which, mood: S.mood }); if ($('#speedo')) $('#speedo').textContent = num(S.liveSpeed || 0) + ' mm/s';
}, 50);

const duration = () => S.course.reduce((a, c) => a + c[1], 0);
function actors() {
  const i = S.items;
  if (S.view === 'compare') return [[i.today, -.11, GREY, 'bisher'], [i.best, .11, HUD, 'neu']];
  if (S.view === 'duel') return S.duel ? [[S.duel[0], -.11, HUD, 'A'], [S.duel[1], .11, ORANGE, 'B']] : [];
  if (S.view === 'manual') return [[i.manual, 0, ORANGE, 'von Hand']];
  return [[i.best, 0, HUD, 'bester bisher']];
}
function at(frames, t) {    // zwischen den 50-Hz-Bildern weich überblenden
  const x = Math.min(frames.length - 1, Math.max(0, t * 50)), a = frames[Math.floor(x)], b = frames[Math.min(frames.length - 1, Math.floor(x) + 1)], u = x % 1;
  const out = a.map((v, n) => v + (b[n] - v) * u); out[15] = a[15];
  const s = a[3] * b[3] + a[4] * b[4] + a[5] * b[5] + a[6] * b[6] < 0 ? -1 : 1; let l = 0;
  for (let n = 3; n < 7; n++) { out[n] = a[n] + (s * b[n] - a[n]) * u; l += out[n] ** 2; }
  for (let n = 3; n < 7; n++) out[n] /= Math.sqrt(l);
  return out;
}
let last = 0;
function tick(now) {
  requestAnimationFrame(tick);
  const dt = Math.min(.1, (now - last) / 1000); last = now;
  let list = [], names = [];
  if (S.view === 'drive') {
    if (S.live.length) list = [{ frame: S.live.at(-1), offset: 0, tint: S.which === 'today' ? GREY : HUD, trail: S.live }];
  } else {
    const all = actors().filter(a => a[0]?.frames), end = duration();
    if (S.playing && end) S.t += dt * S.speed;
    if (S.t > end + .5) S.t = 0;
    list = all.map(([i, offset, tint]) => { const n = Math.min(i.frames.length, Math.floor(S.t * 50) + 1); return { frame: at(i.frames, S.t), offset, tint, trail: i.frames.slice(Math.max(0, n - 160), n) }; });
    names = all.map(a => [a[3], a[2]]); steps(all);
  }
  const key = JSON.stringify(names);
  if (S.names !== key) { S.names = key; $('#names').replaceChildren(...names.map(([n, c]) => { const e = el('span', { textContent: n }); e.style.setProperty('--c', `rgb(${c.map(v => v * 255)})`); return e; })); }
  if (list.length) {
    const c = Scene.cam.target, mean = n => list.reduce((s, a) => s + a.frame[n] + (n === 1 ? a.offset : 0), 0) / list.length, k = Math.hypot(mean(0) - c[0], mean(1) - c[1]) > .4 ? 1 : 1 - Math.exp(-dt * 5);
    c[0] += (mean(0) - c[0]) * k; c[1] += (mean(1) - c[1]) * k;
  }
  const spots = Scene.draw(list), labels = $('#names').children;
  spots.forEach(([x, y], n) => { if (labels[n]) labels[n].style.transform = `translate(${x}px,${y}px) translate(-50%,-100%)`; });
}

// ---- Diagramme ----
function prepare(canvas) {
  const r = devicePixelRatio || 1, w = canvas.clientWidth, h = canvas.clientHeight, x = canvas.getContext('2d');
  if (canvas.width !== Math.round(w * r) || canvas.height !== Math.round(h * r)) { canvas.width = Math.round(w * r); canvas.height = Math.round(h * r); }
  x.setTransform(r, 0, 0, r, 0, 0); x.clearRect(0, 0, w, h); x.font = '12px "BOB Mono",monospace'; x.textBaseline = 'middle'; x.lineWidth = 1; return [x, w, h];
}
function steps(all) {       // welcher Fuß wann am Boden ist
  const [x, w, h] = prepare($('#steps')), end = duration(), left = 104, X = t => left + t / end * (w - left), row = (h - 20) / 4, item = all.at(-1);
  if (!item || !end) return;
  x.fillStyle = C.muted; let t = 0, part = '';
  for (const [name, d] of S.course) { if (x.measureText(PARTS[name]).width + 6 < X(t + d) - X(t)) x.fillText(PARTS[name], X(t) + 4, 8); if (S.t >= t) part = PARTS[name]; x.fillStyle = C.line; x.fillRect(X(t), 0, 1, h); x.fillStyle = C.muted; t += d; }
  LEG_NAMES.forEach((n, i) => {
    const y = 18 + i * row; x.fillStyle = C.muted; x.fillText(n, 0, y + row / 2); x.fillStyle = C.hud; let from = null;
    item[0].frames.forEach((f, n, a) => { const down = f[15] & 1 << i; if (down && from == null) from = n; if (from != null && (!down || n === a.length - 1)) { x.fillRect(X(from / 50), y + 3, Math.max(1, X(n / 50) - X(from / 50)), row - 6); from = null; } });
  });
  x.fillStyle = C.active; x.fillRect(X(Math.min(S.t, end)) - 1, 0, 2, h);
  $('#part').textContent = `${num(Math.min(S.t, end), 1)} s, ${part}. Balken: Fuß am Boden (${item[3]})`;
}
const scrub = e => { const r = $('#steps').getBoundingClientRect(); S.t = Math.max(0, Math.min(1, (e.clientX - r.x - 104) / (r.width - 104))) * duration(); };
$('#steps').onpointerdown = e => { $('#steps').setPointerCapture(e.pointerId); scrub(e); }; $('#steps').onpointermove = e => { if (e.buttons) scrub(e); };
$('#play').onclick = () => { S.playing = !S.playing; $('#play').textContent = S.playing ? 'Pause' : 'Weiter'; };
$$('[data-speed]').forEach(b => { b.onclick = () => { S.speed = +b.dataset.speed; $$('[data-speed]').forEach(o => o.setAttribute('aria-pressed', o === b)); }; });

let hoverProgress = null, hoverDot = null;
function charts() {
  let [x, w, h] = prepare($('#progress')); const H = S.history.slice(-600), L = 34, B = h - 18;
  if (H.length > 1) {
    const all = H.flatMap(p => [p[1], Math.max(p[2], p[1] - 25)]), low = Math.floor(Math.min(...all) / 5) * 5, high = Math.max(low + 5, Math.ceil(Math.max(...all) / 5) * 5);
    const X = i => L + 4 + i / (H.length - 1) * (w - L - 10), Y = v => B - (Math.max(low, v) - low) / (high - low) * (B - 8);
    for (const v of [low, (low + high) / 2, high]) { x.fillStyle = C.line; x.fillRect(L, Y(v), w - L, 1); x.fillStyle = C.muted; x.textAlign = 'right'; x.fillText(num(v), L - 6, Y(v)); }
    x.textAlign = 'left'; x.fillText('Runde ' + H[0][0], L, h - 6); x.textAlign = 'right'; x.fillText(H.at(-1)[0], w, h - 6);
    for (const [n, color] of [[2, C.dim], [1, C.hud]]) { x.strokeStyle = color; x.lineWidth = 2; x.lineJoin = 'round'; x.beginPath(); H.forEach((p, i) => x.lineTo(X(i), Y(p[n]))); x.stroke(); }
    if (hoverProgress != null) { const i = Math.max(0, Math.min(H.length - 1, Math.round((hoverProgress - L - 4) / (w - L - 10) * (H.length - 1)))); x.fillStyle = C.muted; x.fillRect(X(i), 4, 1, B - 4); S.tipProgress = `Runde ${H[i][0]}\nBester ${num(H[i][1], 1)}\nRunde im Schnitt ${num(H[i][2], 1)}`; }
  } else { x.fillStyle = C.muted; x.fillText('Startet mit der Suche', 0, h / 2); S.tipProgress = ''; }
  [x, w, h] = prepare($('#dots')); S.dotAt = [];
  if (S.dots.length) {
    const b = S.items.best, D = [...S.dots, [b.metrics.speed, 100 * b.goals.calm, b.score]], hiX = Math.ceil(Math.max(120, ...D.map(d => d[0])) / 40) * 40, X = v => 40 + Math.max(0, v) / hiX * (w - 54), Y = v => h - 24 - v / 100 * (h - 34);
    for (const v of [0, 50, 100]) { x.fillStyle = C.line; x.fillRect(40, Y(v), w - 40, 1); x.fillStyle = C.muted; x.textAlign = 'right'; x.fillText(v, 32, Y(v)); }
    x.textAlign = 'center'; for (let v = 0; v <= hiX; v += 40) x.fillText(v, X(v), h - 8);
    D.forEach((d, i) => { const best = i === D.length - 1; x.beginPath(); x.arc(X(d[0]), Y(d[1]), best ? 6 : 4, 0, 7); x.fillStyle = best ? C.hud : C.dim; x.fill(); x.lineWidth = 2; x.strokeStyle = css('--color-background'); x.stroke(); S.dotAt.push([X(d[0]), Y(d[1]), d, best]); });
    const m = S.dotAt.at(-1); x.fillStyle = C.text; x.textAlign = m[0] > w - 70 ? 'right' : 'left'; x.fillText('Bester', m[0] + (m[0] > w - 70 ? -11 : 11), m[1] - 8);
  } else { x.fillStyle = C.muted; x.fillText('Startet mit der Suche', 0, h / 2); }
}
const tip = (e, text) => { const t = $('#tip'); t.hidden = !text; t.textContent = text || ''; t.style.left = Math.min(e.clientX + 14, innerWidth - t.offsetWidth - 8) + 'px'; t.style.top = e.clientY + 14 + 'px'; };
$('#progress').onpointermove = e => { hoverProgress = e.offsetX; charts(); tip(e, S.tipProgress); }; $('#progress').onpointerleave = e => { hoverProgress = null; charts(); tip(e, ''); };
$('#dots').onpointermove = e => { const near = (S.dotAt || []).map(d => [Math.hypot(d[0] - e.offsetX, d[1] - e.offsetY), d]).sort((a, b) => a[0] - b[0])[0]; tip(e, near && near[0] < 16 ? `${near[1][3] ? 'Bester\n' : ''}Tempo ${num(near[1][2][0])} mm/s\nRuhe ${num(near[1][2][1])}\nNote ${num(near[1][2][2], 1)}` : ''); };
$('#dots').onpointerleave = e => tip(e, '');
addEventListener('resize', charts);

view('compare'); connect(); document.fonts.ready.then(charts);
Scene.load().catch(() => {}).then(() => { if (Scene.error()) chat({ who: 'log', text: Scene.error() }); requestAnimationFrame(tick); });
