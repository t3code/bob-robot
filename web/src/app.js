const $ = id => document.getElementById(id);
const STATES = ['RUHE', 'WACHT AUF', 'AKTIV', 'LEGT SICH HIN', 'UMGEKIPPT'];
const REST = 0, ACTIVE = 2, FALLEN = 4;                 // brain::State
const M_CALIBRATION = 3, M_ESTOP = 4;                   // servo::Mode
const JOINTS = ['lf.hip', 'lf.lift', 'rf.hip', 'rf.lift', 'lr.hip', 'lr.lift', 'rr.hip', 'rr.lift'];
const JOINT_TITLES = ['VORN LINKS HÜFTE', 'VORN LINKS HEBEN', 'VORN RECHTS HÜFTE', 'VORN RECHTS HEBEN', 'HINTEN LINKS HÜFTE', 'HINTEN LINKS HEBEN', 'HINTEN RECHTS HÜFTE', 'HINTEN RECHTS HEBEN'];
const JOINT_LABELS = ['VL', 'VR', 'HL', 'HR'].flatMap(leg => [leg + ' HÜFTE', leg + ' HEBEN']);
const RANGE = [{ min: -12, mount: 0, max: 36 }, { min: -2, mount: 0, max: 65 }];   // Hüfte, Heben
const PINS = [1, 2, 5, 6, 7, 8, 15, 16, 42];

const S = { st: 0, m: 0, dry: 0, cal: 0, imu: 0, r: 0, p: 0, a: [0, 2, 0, 2, 0, 2, 0, 2], me: 0, g: -1, gt: 0, gait: 0, mood: 1, amt: 1, spd: 1 };
let lookMode = false;
const shown = { r: 0, p: 0, a: [...S.a], mv: [0, 0] };
let ws = null, lastMessage = 0, ping = null, calibration = null, joint = 0;
const online = () => ws && ws.readyState === 1 && performance.now() - lastMessage < 1500;
const mine = () => online() && S.me === 1;

/* ---------- Verbindung ---------- */
function send(message) { if (ws && ws.readyState === 1) ws.send(typeof message === 'string' ? message : JSON.stringify(message)); }

// Nie auf den Browser warten: Hängt ein Versuch oder eine tote Verbindung, braucht er zum Aufgeben sonst Minuten.
const GIVE_UP_MS = 4000, HINT_AFTER_MS = 8000;
let triedAt = 0, offlineSince = 0;
function reconnect(pause) { const socket = ws; ws = null; if (socket) socket.close(); clearTimeout(reconnect.timer); reconnect.timer = setTimeout(connect, pause); }

function connect() {
  triedAt = performance.now();
  const socket = ws = new WebSocket(`ws://${location.host}/ws`);
  socket.binaryType = 'arraybuffer';
  socket.onopen = () => { if (ws === socket) lastMessage = performance.now(); };
  socket.onmessage = e => {
    if (ws !== socket) return;
    lastMessage = performance.now();
    if (typeof e.data !== 'string') {
      const v = new DataView(e.data);
      if (v.byteLength === 5 && v.getUint8(0) === 2) { const ms = (performance.now() | 0) - v.getInt32(1, true); ping = ping == null ? ms : ping * .6 + ms * .4; }
      return;
    }
    let d; try { d = JSON.parse(e.data); } catch (_) { return; }
    if (d.t === 's') { const before = { ...S }; Object.assign(S, d); onTelemetry(before); }
    else if (d.t === 'cal') { calibration = d.cal; showJoint(); }
    else if (d.t === 'note') note(d.text, d.error);
    else if (d.t === 'ask') { $('askText').textContent = 'Ein anderes Handy möchte BOB steuern. Übergeben?'; $('ask').dataset.id = d.id; if (!$('ask').open) $('ask').show(); clearTimeout(askTimer); askTimer = setTimeout(() => $('ask').close(), 15000); }   // nie modal: NOT-HALT und Sticks bleiben bedienbar
  };
  socket.onclose = () => { if (ws === socket) reconnect(700); };
  socket.onerror = () => socket.close();
}

let noteTimer = 0, askTimer = 0;
function note(text, error) { $('note').textContent = text; $('note').classList.toggle('error', !!error); clearTimeout(noteTimer); noteTimer = setTimeout(() => { $('note').textContent = ''; }, 5000); }

/* ---------- Töne ---------- */
const Sound = (() => {
  let ctx = null, hum = null, on = localStorage.getItem('sound') !== '0';
  const start = () => {
    if (ctx) return; const A = window.AudioContext || window.webkitAudioContext; if (!A) return;
    ctx = new A(); const o = ctx.createOscillator(), f = ctx.createBiquadFilter(); hum = ctx.createGain(); hum.gain.value = 0;
    o.type = 'sawtooth'; o.frequency.value = 95; f.type = 'bandpass'; f.frequency.value = 420; o.connect(f).connect(hum).connect(ctx.destination); o.start();
  };
  addEventListener('pointerdown', start, { once: true });
  return {
    beep(...notes) { if (!ctx || !on) return; notes.forEach((hz, i) => { const o = ctx.createOscillator(), g = ctx.createGain(), t = ctx.currentTime + i * .09; o.type = 'square'; o.frequency.value = hz; g.gain.setValueAtTime(.05, t); g.gain.exponentialRampToValueAtTime(.001, t + .08); o.connect(g).connect(ctx.destination); o.start(t); o.stop(t + .09); }); },
    servo(level) { if (hum) hum.gain.setTargetAtTime(on ? Math.min(level, 1) * .06 : 0, ctx.currentTime, .05); },
    toggle() { on = !on; localStorage.setItem('sound', on ? '1' : '0'); return on; },
    get on() { return on; },
  };
})();

/* ---------- Sticks: erscheinen dort, wo der Daumen aufsetzt ---------- */
class Stick {
  constructor(zone) {
    this.x = this.y = 0; this.pointer = null; this.zone = zone; this.base = zone.querySelector('.base'); this.knob = zone.querySelector('b');
    zone.addEventListener('pointerdown', e => {
      if (this.pointer !== null || zone.classList.contains('off')) return;
      this.pointer = e.pointerId; zone.setPointerCapture(e.pointerId);
      const r = zone.getBoundingClientRect(); this.ox = e.clientX; this.oy = e.clientY;
      this.base.style.left = e.clientX - r.left + 'px'; this.base.style.top = e.clientY - r.top + 'px'; zone.classList.add('active'); e.preventDefault();
    });
    zone.addEventListener('pointermove', e => {
      if (e.pointerId !== this.pointer) return;
      // Nahe am Bildrand ist der Weg kürzer, damit voller Ausschlag in jede Richtung erreichbar bleibt.
      const R = this.base.offsetWidth / 2, reach = room => Math.max(40, Math.min(R, room - 12)), dx = e.clientX - this.ox, dy = this.oy - e.clientY;
      let x = dx / reach(dx < 0 ? this.ox : innerWidth - this.ox), y = dy / reach(dy < 0 ? innerHeight - this.oy : this.oy); const l = Math.hypot(x, y); if (l > 1) { x /= l; y /= l; }
      this.knob.style.transform = `translate(${x * R}px,${-y * R}px)`; this.x = Stick.curve(x); this.y = Stick.curve(y);
    });
    for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) zone.addEventListener(type, e => { if (e.pointerId === this.pointer) this.release(); });
  }
  release() { this.pointer = null; this.x = this.y = 0; this.zone.classList.remove('active'); this.knob.style.transform = this.base.style.left = this.base.style.top = ''; }
  static curve(v) { const a = Math.max(0, (Math.abs(v) - .08) / .92); return Math.sign(v) * (.4 * a + .6 * a * a * a); }
}
const left = new Stick($('stickL')), right = new Stick($('stickR')), height = $('height');
height.addEventListener('dblclick', () => { height.value = 0; });

let seq = 0;
function sendDrive() {
  if (!mine() || document.hidden || S.st !== ACTIVE || ws.bufferedAmount > 64) return;   // bei Stau auslassen: nur das Neueste zählt
  const i8 = v => Math.round(Math.max(-1, Math.min(1, v)) * 127), b = new DataView(new ArrayBuffer(8));
  b.setUint8(0, 1); b.setUint8(1, seq = (seq + 1) & 255);
  b.setInt8(2, i8(left.y)); b.setInt8(3, i8(-left.x));       // Stick rechts: rechts herum
  b.setInt8(4, i8(right.x)); b.setInt8(5, i8(-right.y));     // Stick rechts: rechte Seite tiefer, Stick vor: Nase tiefer
  b.setUint8(6, 128 + Math.round(height.value * 1.27)); b.setUint8(7, lookMode ? 1 : 0);
  ws.send(b.buffer);
}
setInterval(sendDrive, 40);
setInterval(() => {
  if (ws && ws.readyState === 1 && !document.hidden) { const b = new DataView(new ArrayBuffer(5)); b.setUint8(0, 2); b.setInt32(1, performance.now() | 0, true); ws.send(b.buffer); }
  const now = performance.now();
  if (ws && now - Math.max(triedAt, lastMessage) > GIVE_UP_MS) reconnect(300);
  if (online() || document.hidden) { if (offlineSince) { offlineSince = 0; note(''); } }
  else if (!offlineSince) offlineSince = now;
  else if (now - offlineSince > HINT_AFTER_MS) note('BOB antwortet nicht. WLAN verbunden? Dann mobile Daten kurz ausschalten.', true);
  refresh();
}, 500);
document.addEventListener('visibilitychange', () => { if (document.hidden) { left.release(); right.release(); } else if (!online()) reconnect(0); });
addEventListener('online', () => { if (!online()) reconnect(0); });

/* ---------- Anzeige ---------- */
function stateText() {
  if (!online()) return '';
  if (S.m === M_ESTOP) return 'NOT-HALT';
  return (S.m === M_CALIBRATION ? 'KALIBRIERUNG' : STATES[S.st]) + (S.dry ? ' – TROCKENLAUF' : '');
}
function refresh() {
  const on = online(), estop = on && S.m === M_ESTOP, drive = mine() && S.st === ACTIVE;
  $('link').classList.toggle('on', on); $('link').textContent = on ? (ping == null ? 'VERBUNDEN' : Math.round(ping) + ' ms') : 'VERBINDE';
  $('state').textContent = stateText(); $('state').classList.toggle('alarm', estop || S.st === FALLEN);
  $('stop').classList.toggle('dead', !on);
  $('rssi').textContent = on && S.rssi ? S.rssi + ' dBm' : '';
  for (const s of [left, right]) { s.zone.classList.toggle('off', !drive); if (!drive && s.pointer !== null) s.release(); }
  height.disabled = !drive;
  const p = $('power'); p.disabled = !mine() || S.st === FALLEN;
  p.textContent = estop ? 'FREIGEBEN' : S.m === M_CALIBRATION || S.st !== REST ? 'AUS' : S.cal ? 'AN' : 'TROCKENLAUF';
  $('take').hidden = !on || S.me === 1; $('take').textContent = S.me === 2 ? 'STEUERUNG ÜBERNEHMEN' : 'STEUERUNG ANFRAGEN';
  const t = tempoIndex(); $('tempo').disabled = !mine(); $('tempo').setAttribute('aria-label', 'Tempo ' + (t + 1) + ' von 3'); $('tempo').querySelectorAll('i').forEach((bar, i) => bar.classList.toggle('on', i <= t));
  document.querySelectorAll('[data-gesture]').forEach(b => { b.disabled = !drive; b.setAttribute('aria-pressed', S.g >= 0 && GESTURES[S.g][0] === b.dataset.gesture); });
  $('gestureHint').textContent = drive ? 'Antippen, BOB macht es im Stehen. Loslaufen bricht ab.' : 'Erst BOB einschalten, dann gehen die Gesten.';
  document.querySelectorAll('#eyeGrid button').forEach(b => { b.disabled = !mine(); b.setAttribute('aria-pressed', b.dataset.eyes === chosenEyes); });
  if (!$('panel').hidden) { styleView(); telemetry(); calibrationView(); }
}
function onTelemetry(before) {
  if (before.m !== S.m && S.m === M_ESTOP) { Sound.beep(300, 200); if (navigator.vibrate) navigator.vibrate(120); }
  if (before.st !== S.st) { if (S.st === 1) Sound.beep(440, 660, 880); if (S.st === 3) Sound.beep(880, 660, 440); }
  if (before.al === 1 && S.al > 1) { note(S.alt, S.al === 3); send({ c: 'cal', op: 'get' }); }
  let moved = 0; for (let i = 0; i < 8; i++) moved += Math.abs(S.a[i] - before.a[i]); Sound.servo(S.st === REST ? 0 : moved / 40);
  if (S.g >= 0 && S.st === ACTIVE) {   // Töne der Geste, passend zur Bewegung
    const from = before.g === S.g && before.gt <= S.gt ? before.gt : -1;
    for (const [ms, ...notes] of GESTURES[S.g][2]) if (ms > from && ms <= S.gt) Sound.beep(...notes);
  }
  if (before.st !== S.st || before.m !== S.m || before.me !== S.me || before.g !== S.g || ['gait', 'mood', 'amt', 'spd', 'al', 'alt'].some(k => before[k] !== S[k])) refresh();
}
let lastFrame = 0;
(function frame(now) {
  const step = Math.min(now - lastFrame, 100), k = 1 - Math.exp(-step / 50); lastFrame = now;   // Telemetrie kommt mit 15 Hz, das Bild läuft weich
  shown.r += (S.r - shown.r) * k; shown.p += (S.p - shown.p) * k; for (let i = 0; i < 8; i++) shown.a[i] += (S.a[i] - shown.a[i]) * k;
  for (let i = 0; i < 2; i++) shown.mv[i] += ((online() && S.mv ? S.mv[i] * S.spd : 0) - shown.mv[i]) * k;
  Horizon.moveFloor(shown.mv[0], shown.mv[1], step / 1000);
  if ($('panel').hidden && !document.hidden) Horizon.draw(shown.a, shown.r, shown.p, online() && S.imu);
  requestAnimationFrame(frame);
})(0);

/* ---------- Bedienung ---------- */
const click = (id, f) => $(id).addEventListener('click', e => { Sound.beep(1200); f(e); });
$('stop').addEventListener('pointerdown', e => { send('stop'); if (!online()) note('Kommt nicht an! NOT-HALT auf BOBs Display drücken.', true); e.preventDefault(); });
$('stop').addEventListener('click', () => { if (S.m !== M_ESTOP) send('stop'); });   // Tastatur
click('power', () => {
  if (S.m === M_ESTOP) return send({ c: 'reset' });
  if (S.m === M_CALIBRATION || S.st !== REST) return send({ c: 'off' });
  send({ c: S.cal ? 'on' : 'dry' });
});
click('take', () => send({ c: 'take' }));
const TEMPO = [.5, .75, 1];   // Anteil vom Tempo der Gangart, ein Balken ist ruhig
function tempoIndex() { return TEMPO.reduce((best, s, i) => Math.abs(s - S.spd) < Math.abs(TEMPO[best] - S.spd) ? i : best, 0); }
click('tempo', () => { S.spd = TEMPO[(tempoIndex() + 1) % 3]; send({ c: 'style', speed: S.spd }); refresh(); });
$('lookMode').addEventListener('pointerdown', e => e.stopPropagation());   // der Stick darunter soll nicht anspringen
click('lookMode', () => { lookMode = !lookMode; $('lookMode').setAttribute('aria-pressed', lookMode); $('stickR').querySelector('.hint').textContent = lookMode ? 'DREHEN' : 'NEIGEN'; });

/* ---------- Gangart und Charakter ---------- */
GAITS.forEach(([id, title, , speed], i) => {
  const b = document.createElement('button'), info = document.createElement('small'); b.dataset.gait = id; info.textContent = `rund ${speed} mm/s`; b.append(title, info);
  b.addEventListener('click', () => { S.gait = i; send({ c: 'style', gait: id }); Sound.beep(1200); refresh(); }); $('gaitGrid').append(b);
});
MOODS.forEach(([id, title], i) => {
  const b = document.createElement('button'); b.textContent = title; b.dataset.mood = id;
  b.addEventListener('click', () => { S.mood = i; send({ c: 'style', mood: id }); Sound.beep(1200); refresh(); }); $('moodGrid').append(b);
});
for (const [id, key, field] of [['speed', 'speed', 'spd'], ['amount', 'amount', 'amt']]) {
  $(id).addEventListener('input', e => { $(id + 'Out').textContent = e.target.value + ' %'; });
  $(id).addEventListener('change', e => { S[field] = e.target.value / 100; send({ c: 'style', [key]: S[field] }); refresh(); });
}
const MOOD_TEXT = ['BOB macht nur, was du steuerst.', 'Steht ruhig da und schaut sich ab und zu um.', 'Schaut oft umher und legt sich in die Kurve.', 'Federt beim Laufen und trägt die Nase hoch.', 'Duckt sich, läuft langsamer und schaut nach unten.'];
function styleView() {
  if ($('gait').hidden) return;
  document.querySelectorAll('#gaitGrid button').forEach((b, i) => { b.disabled = !mine(); b.setAttribute('aria-pressed', i === S.gait); });
  document.querySelectorAll('#moodGrid button').forEach((b, i) => { b.disabled = !mine(); b.setAttribute('aria-pressed', i === S.mood); });
  $('speed').disabled = !mine(); $('amount').disabled = !mine() || S.mood === 0;
  for (const [id, field] of [['speed', 'spd'], ['amount', 'amt']]) if (!$(id).matches(':active')) { $(id).value = Math.round(S[field] * 100); $(id + 'Out').textContent = $(id).value + ' %'; }
  $('styleHint').textContent = MOOD_TEXT[S.mood];
  $('gaitHint').textContent = GAITS[S.gait][2] + '.' + (GAITS[S.gait][3] > 100 ? ' Nur auf dem Boden fahren, nicht auf dem Tisch.' : '');
}

/* ---------- Gesten und Augen ---------- */
function gestureButton(parent, id, extra, label) {
  const b = document.createElement('button'); b.textContent = label || GESTURES.find(g => g[0] === id)[1]; b.dataset.gesture = id; if (extra) b.className = 'extra';
  b.addEventListener('click', () => send({ c: 'gesture', id })); parent.append(b);
}
['wave', 'hula', 'dance'].forEach(id => gestureButton($('quick'), id)); gestureButton($('quick'), 'joy', true); gestureButton($('quick'), 'paw', true, 'PFOTE');
{ const more = document.createElement('button'); more.textContent = 'MEHR'; more.id = 'more'; more.addEventListener('click', () => openPage('gestures')); $('quick').append(more); }
GESTURES.forEach(g => gestureButton($('gestureGrid'), g[0]));
let chosenEyes = 'auto';
[['auto', 'AUTOMATISCH'], ...EXPRESSIONS].forEach(([id, title]) => {
  const b = document.createElement('button'); b.textContent = title; b.dataset.eyes = id;
  b.addEventListener('click', () => { chosenEyes = id; send({ c: 'eyes', e: id }); Sound.beep(1200); refresh(); }); $('eyeGrid').append(b);
});
{
  const pad = $('lookPad'), dot = pad.querySelector('b'); let pointer = null, last = 0;
  const move = e => {
    if (e.pointerId !== pointer) return;
    const r = pad.getBoundingClientRect(), n = v => Math.max(-1, Math.min(1, v)), x = n((e.clientX - r.left) / r.width * 2 - 1), y = n((e.clientY - r.top) / r.height * 2 - 1);
    dot.style.left = (x + 1) * 50 + '%'; dot.style.top = (y + 1) * 50 + '%';
    if (performance.now() - last > 100) { last = performance.now(); send({ c: 'look', x: +x.toFixed(2), y: +y.toFixed(2) }); }
  };
  pad.addEventListener('pointerdown', e => { if (!mine() || pointer !== null) return; pointer = e.pointerId; pad.setPointerCapture(pointer); pad.classList.add('active'); last = 0; move(e); });
  pad.addEventListener('pointermove', move);
  for (const type of ['pointerup', 'pointercancel']) pad.addEventListener(type, e => { if (e.pointerId === pointer) { pointer = null; pad.classList.remove('active'); dot.style.left = dot.style.top = ''; } });
}
click('askYes', () => { send({ c: 'give', id: +$('ask').dataset.id }); $('ask').close(); });
click('askNo', () => $('ask').close());

function openPage(name) {
  $('panel').hidden = !name; $('menu').setAttribute('aria-expanded', !!name); if (!name) return;
  document.querySelectorAll('.page').forEach(p => { p.hidden = p.id !== name; });
  document.querySelectorAll('nav [data-page]').forEach(b => b.setAttribute('aria-current', b.dataset.page === name));
  if (name === 'calibration') send({ c: 'cal', op: 'get' });
  refresh();
}
click('menu', () => openPage('gait')); click('close', () => openPage(null));
document.querySelectorAll('nav [data-page]').forEach(b => b.addEventListener('click', () => openPage(b.dataset.page)));
click('sound', e => e.target.setAttribute('aria-pressed', Sound.toggle())); $('sound').setAttribute('aria-pressed', Sound.on);
click('level', () => send({ c: 'level' }));

// Vollbild geht im Browser nur nach einer Berührung. Auf Handy und Tablet schaltet deshalb jedes Antippen dorthin,
// bis man es mit dem Knopf abwählt.
let wantFullscreen = (localStorage.getItem('fullscreen') ?? (matchMedia('(pointer: coarse)').matches ? '1' : '0')) === '1';
function applyFullscreen() {
  if (!document.fullscreenEnabled || wantFullscreen === !!document.fullscreenElement) return;
  (wantFullscreen ? document.documentElement.requestFullscreen({ navigationUI: 'hide' }) : document.exitFullscreen()).catch(() => {});
}
$('fullscreen').hidden = !document.fullscreenEnabled; $('fullscreen').setAttribute('aria-pressed', wantFullscreen);
click('fullscreen', () => { wantFullscreen = !wantFullscreen; localStorage.setItem('fullscreen', wantFullscreen ? '1' : '0'); $('fullscreen').setAttribute('aria-pressed', wantFullscreen); applyFullscreen(); });
document.addEventListener('pointerup', e => { if (wantFullscreen && !e.target.closest?.('#fullscreen')) applyFullscreen(); }, true);

// Das WLAN-Anmeldefenster von Android lädt neu, wenn man nach unten zieht, und nimmt dabei dem Stick den Finger weg.
// Es lässt das nur, solange die Seite nicht ganz oben steht. Also bleibt sie dort immer 2 px weiter unten.
if (/Android.*; wv\)/.test(navigator.userAgent)) {
  const keepDown = () => { if (scrollY < 2) scrollTo(0, 2); };
  document.documentElement.classList.add('portal'); keepDown();
  for (const type of ['load', 'resize', 'scroll', 'pointerdown', 'pointerup']) addEventListener(type, keepDown, true);
  $('portalUrl').textContent = location.origin; $('portal').hidden = false;
}
click('portalOk', () => { $('portal').hidden = true; });

// Den echten Installationsdialog gibt es nur über https. Also den Weg im Browser zeigen.
const INSTALL = {
  ios: ['Diese Seite in Safari öffnen', 'Auf das Teilen-Symbol tippen (Quadrat mit Pfeil nach oben)', '„Zum Home-Bildschirm“ wählen', '„Hinzufügen“ antippen'],
  android: ['Diese Seite in Chrome öffnen', 'Oben rechts auf die drei Punkte tippen', '„Zum Startbildschirm hinzufügen“ wählen', 'Mit „Hinzufügen“ bestätigen'],
  desktop: ['Browserfenster verkleinern, bis der Desktop zu sehen ist', 'Das Symbol links neben der Adresse auf den Desktop ziehen'],
};
function installDevice() {
  const ua = navigator.userAgent;
  if (/Android/.test(ua)) return 'android';
  return /iPhone|iPad|iPod/.test(ua) || (/Macintosh/.test(ua) && navigator.maxTouchPoints > 1) ? 'ios' : 'desktop';
}
$('install').hidden = !!navigator.standalone || matchMedia('(display-mode: standalone), (display-mode: fullscreen)').matches;
click('install', () => {
  const device = installDevice(), show = $('installHelp').hidden;
  $('installHelp').hidden = !show; $('install').setAttribute('aria-expanded', show);
  $('installSteps').replaceChildren(...INSTALL[device].map(text => { const li = document.createElement('li'); li.textContent = text; return li; }));
  $('installNote').textContent = (device === 'desktop' ? '' : 'Im Anmeldefenster des WLANs geht das nicht, nur im richtigen Browser. ') + 'Das Symbol funktioniert, wenn das Gerät im WLAN von BOB ist.';
});

JOINTS.forEach((_, i) => { const d = document.createElement('div'); d.className = 'bar'; d.innerHTML = '<span></span><i><b></b></i><output></output>'; d.firstChild.textContent = JOINT_LABELS[i]; $('bars').append(d); });
function telemetry() {
  if ($('telemetry').hidden) return;
  [...$('bars').children].forEach((d, i) => { const r = RANGE[i % 2]; d.querySelector('b').style.left = Math.max(0, Math.min(100, (S.a[i] - r.min) / (r.max - r.min) * 100)) + '%'; d.lastChild.textContent = S.a[i].toFixed(1) + '°'; });
  const facts = { ZUSTAND: stateText() || 'GETRENNT', KALIBRIERT: S.cal ? 'JA' : 'NEIN', GANG: `${GAITS[S.gait][1]}, ${Math.round(S.spd * 100)} %`, CHARAKTER: MOODS[S.mood][1], LAGESENSOR: S.imu ? `ROLL ${S.r}° NICK ${S.p}°` : 'FEHLT', 'AUGEN-OLED': S.oled ? 'OK' : 'FEHLT', AKKU: 'EXT (nicht gemessen)', WLAN: S.rssi ? S.rssi + ' dBm' : '–', HANDYS: S.cl ?? '–', LAUFZEIT: S.up == null ? '–' : Math.floor(S.up / 60) + ' min', SPEICHER: S.heap == null ? '–' : `${S.heap} kB / ${S.psram} kB`, 'TAKT 50 HZ': S.tick == null ? '–' : `max. ${S.tick} µs, Abw. ${S.jit} µs`.replace(/µ/g, 'u'), BUSFEHLER: S.err ?? '–' };
  $('facts').replaceChildren(...Object.entries(facts).flatMap(([k, v]) => { const a = document.createElement('dt'), b = document.createElement('dd'); a.textContent = k; b.textContent = v; return [a, b]; }));
}

/* ---------- Kalibrierung ---------- */
const cal = (op, extra) => send({ c: 'cal', op, ...extra }), range = () => RANGE[joint % 2];
JOINT_LABELS.forEach((label, i) => { const b = document.createElement('button'); b.textContent = label; b.onclick = () => { joint = i; showJoint(); }; $('joints').append(b); });
PINS.forEach(p => $('pin').append(new Option('IO' + p, p)));
function showJoint() {
  [...$('joints').children].forEach((b, i) => { b.setAttribute('aria-current', i === joint); b.classList.toggle('done', !!calibration && calibration.joints[JOINTS[i]].confirmed); });
  $('jointName').textContent = JOINT_TITLES[joint];
  $('jointHint').textContent = joint % 2 ? 'Beim Zucken muss der Fuß kurz nach unten gehen. Sonst: Richtung umkehren.' : 'Beim Zucken muss das Bein kurz vom Körper weg schwenken. Sonst: Richtung umkehren.';
  document.querySelectorAll('[data-goto]').forEach(b => { b.textContent = range()[b.dataset.goto] + '°'; });
  if (!calibration) return;
  const c = calibration.joints[JOINTS[joint]]; $('trim').textContent = (c.trimDeg > 0 ? '+' : '') + c.trimDeg.toFixed(0) + '°'; $('scale').textContent = c.usPerDeg.toFixed(1); $('pin').value = c.pin;
}
function calibrationView() {
  if ($('calibration').hidden) return;
  const auto = S.al === 1, active = mine() && S.m === M_CALIBRATION && !auto;
  $('calHint').textContent = auto ? S.alt + ' … Bitte den Tisch nicht anstoßen.' : active ? 'Erst MITTE antippen und dann die Hebel aufstecken. Danach jedes Gelenk einzeln prüfen und bestätigen. HEBER AUTOMATISCH: BOB liegt dafür ohne Sohlen flach auf dem Tisch.' : 'Zuerst STARTEN antippen, vorher ist alles gesperrt. BOB aufbocken, die Füße müssen frei sein. Die Servohebel sind noch nicht festgeschraubt.';
  $('calStart').disabled = !mine() || S.m !== 0 || S.st !== REST; $('calMid').disabled = !active; $('calAuto').disabled = !active; $('calEnd').disabled = !active && !(mine() && auto);
  $('jointBox').querySelectorAll('button,select').forEach(b => { b.disabled = !active; });
  for (const id of ['calSave', 'calImport']) $(id).disabled = !mine(); $('calExport').disabled = !calibration;
}
const move = v => cal('move', { j: joint, v }), edit = (k, v) => cal('set', { j: joint, k, v });
click('calStart', () => cal('start')); click('calMid', () => cal('mid')); click('calAuto', () => cal('auto')); click('calEnd', () => send({ c: 'off' })); click('calSave', () => cal('save'));
click('twitch', () => { const j = joint, m = range().mount; cal('move', { j, v: m + 8 }); setTimeout(() => cal('move', { j, v: m }), 450); });
click('flip', () => edit('dir', -calibration.joints[JOINTS[joint]].direction));
click('hold', () => move(S.a[joint])); click('confirm', () => edit('ok', 1));
document.querySelectorAll('[data-goto]').forEach(b => b.addEventListener('click', () => move(range()[b.dataset.goto])));
document.querySelectorAll('[data-edit]').forEach(b => b.addEventListener('click', () => { const c = calibration.joints[JOINTS[joint]], k = b.dataset.edit; edit(k, (k === 'trim' ? c.trimDeg : c.usPerDeg) + +b.dataset.by); }));
$('pin').addEventListener('change', e => { edit('pin', +e.target.value); cal('get'); });
click('calExport', () => { const a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([JSON.stringify(calibration, null, 1)], { type: 'application/json' })); a.download = 'bob-kalibrierung.json'; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 1000); });
click('calImport', () => $('calFile').click());
$('calFile').addEventListener('change', async e => { const f = e.target.files[0]; e.target.value = ''; if (!f) return; if (f.size > 4000) return note('Datei ist zu groß', true); try { cal('import', { cal: JSON.stringify(JSON.parse(await f.text())) }); } catch (_) { note('Keine gültige Datei', true); } });

showJoint(); refresh(); connect();
