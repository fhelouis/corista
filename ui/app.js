// FCP CORISTA - stato, assistente, testata e pannello dei ritocchi. Il disegno e il mouse stanno in editor.js.
// Il motore manda eventi (clips, clip, notes, state, t, params) e riceve comandi JSON (vedi plugin/core/CoristaCore.cpp).
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
'use strict';
let IT = false;
const T = (en, it) => IT ? it : en;
const H = window.corista || window.coristaMock();
const $ = s => document.querySelector(s);
const el = (t, c, html) => { const e = document.createElement(t); if (c) e.className = c; if (html != null) e.innerHTML = html; return e; };
const esc = t => String(t).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const store = async k => { try { return H.store ? await H.store(k) : localStorage.getItem('corista.' + k); } catch (e) { return null; } };
const storeSet = (k, v) => { try { if (H.storeSet) H.storeSet(k, v); else localStorage.setItem('corista.' + k, v); } catch (e) {} };
const clamp = (v, a, b) => Math.min(b, Math.max(a, v));
const send = o => H.send(o);
const NAMES = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'], NAMES_IT = ['Do', 'Do♯', 'Re', 'Re♯', 'Mi', 'Fa', 'Fa♯', 'Sol', 'Sol♯', 'La', 'La♯', 'Si'];
const pc = i => (IT ? NAMES_IT : NAMES)[((i % 12) + 12) % 12];
const noteName = m => { const r = Math.round(m); return pc(r) + (Math.floor(r / 12) - 1); };
const fAuto = 1, fChrom = 2;  // Note.flags: 1 da controllare, 2 fuori scala

const S = { clips: new Map(), st: { key: { root: 0, scale: 'major', mask: 2741, tuning: 0, auto: true, guesses: [], hist: [] }, style: { key: 'natural' } }, t: { pos: 0, play: false }, p: { active: 1, output: 0, live: 0, speed: 25, amount: 100 }, scales: [], sel: new Set(), got: false };
const key = (c, n) => c + ':' + n;
const tune = () => (S.st.key.tuning || 0) / 100;
const inScale = m => (S.st.key.mask >> (((m - S.st.key.root) % 12 + 12) % 12)) & 1;
function nearestInScale(v) { let b = Math.round(v - tune()), d = 99; for (let m = Math.floor(v) - 6; m <= v + 7; m++) if (inScale(m) && Math.abs(v - tune() - m) < d) { d = Math.abs(v - tune() - m); b = m; } return b + tune(); }
const vis = c => c.vis || c.notes || [];  // note che si vedono: sotto una copia incollata la voce di prima non suona
function under(c) { if (c.poly) return c.notes; const k = c.notes.filter(n => n.cp); return k.length ? c.notes.filter(n => n.cp || k.reduce((s, o) => s + Math.max(0, Math.min(o.oe, n.oe) - Math.max(o.os, n.os)), 0) <= 0.6 * (n.oe - n.os)) : c.notes; }
function selected() { const r = []; for (const c of S.clips.values()) for (const n of c.notes || []) if (S.sel.has(key(c.id, n.id))) r.push({ c, n }); return r; }
function edit(list, fn) {  // fn(nota) -> campi cambiati; un solo passo di annulla per ripresa
  const by = new Map();
  for (const { c, n } of list) { const o = fn(n, c); if (!o) continue; if (!by.has(c.id)) by.set(c.id, []); by.get(c.id).push(Object.assign({ id: n.id }, o)); }
  for (const [clip, notes] of by) send({ type: 'edit', clip, notes });
}
const i16 = b => { const s = atob(b), u = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) u[i] = s.charCodeAt(i); return new Int16Array(u.buffer); };
const i8 = b => { const s = atob(b), u = new Int8Array(s.length); for (let i = 0; i < s.length; i++) u[i] = s.charCodeAt(i); return u; };

// si collega al motore solo quando l'editor e' pronto (chiamata in fondo a editor.js)
const connect = () => H.onEvent(e => {
  if (e.type === 'clips') {
    const ids = new Set(e.clips.map(c => c.id));
    for (const k of [...S.clips.keys()]) if (!ids.has(k)) S.clips.delete(k);
    for (const c of e.clips) S.clips.set(c.id, Object.assign(S.clips.get(c.id) || { notes: [] }, c));
    S.got = true; layout();
  } else if (e.type === 'clip') {
    const fresh = ![...S.clips.values()].some(c => c.pitch);
    S.clips.set(e.id, Object.assign(S.clips.get(e.id) || { notes: [] }, { id: e.id, start: e.start, len: e.len, hop: e.hop, pitch: i16(e.pitch), db: i8(e.db), ready: true, poly: !!e.poly, inst: e.inst || '' }));
    if (fresh || S.justCaptured) { S.justCaptured = false; V.want = e.id; }
  } else if (e.type === 'notes') {
    const c = S.clips.get(e.id);
    for (const n of e.notes) if (n.y) n.y = i16(n.y);
    if (c && e.patch) { const by = new Map(e.notes.map(n => [n.id, n])); c.notes = c.notes.map(n => by.get(n.id) || n); }
    else if (c) { c.notes = e.notes; if (e.curve) c.curve = i16(e.curve); if (V.want === e.id) { V.want = 0; V.fit(); } }
    if (c) c.vis = under(c).filter(n => !n.x);  // le note tolte con Canc non si vedono
    insp();
  } else if (e.type === 'voices') {  // accordi: altezza e livello di ogni nota
    const c = S.clips.get(e.id); if (c) c.v = new Map(e.v.map(v => [v.id, { at: v.at, h: v.hop, p: i16(v.p), d: i8(v.d) }]));
  } else if (e.type === 'added') {
    if (e.ok) S.sel = new Set([key(e.clip, e.id)]); else say(T('No note sounds there.', 'Lì non suona nessuna nota.'), 4000);
  } else if (e.type === 'pasted') {
    S.sel = new Set(e.ids.map(i => key(e.clip, i))); side(); insp();
    if (!e.ids.length) say(T('Nothing fits there: the take ends before.', 'Lì non ci sta: la ripresa finisce prima.'), 5000);
  } else if (e.type === 'ui') { if (Array.isArray(e.data.map)) TM.a = e.data.map.filter(x => x && x.bpm > 0 && x.n > 0 && x.d > 0);
  } else if (e.type === 'state') { const was = S.st; S.st = e; if (was.armed && !e.armed) S.justCaptured = true; side(); insp(); }
  else if (e.type === 't') { V.clock(e); S.t = e; if (S.p.live > 0.5) V.live(e); S.tAt = performance.now(); warn(); if (!S.st.armed !== !S.lastArm) { S.lastArm = S.st.armed; } status(); }
  else if (e.type === 'params') { Object.assign(S.p, e.values); head(); liveUi(); }
  else if (e.type === 'scales') { S.scales = e.scales; side(); }
  else if (e.type === 'project') { S.proj = e; insp(); warn(); }
  else if (e.type === 'exported') { S.msg = e.ok ? T('Saved: ', 'Salvato: ') + e.path : T('Nothing to export yet.', 'Non c\'è ancora niente da esportare.'); S.msgT = Date.now() + 9000; status(); }
  V.dirty = true;
});

// ---------------------------------------------------------------- testata
function range(i, v) { i.value = v; i.style.setProperty('--p', 100 * (v - i.min) / (i.max - i.min) + '%'); }
const say = (m, ms) => { S.msg = m; S.msgT = Date.now() + ms; status(); };
// accordi: ogni nota ha la sua curva; voce: una curva sola per tutta la ripresa
const trk = (c, n) => { if (!c.poly && n.cp) return n.y ? { p: c.pitch.subarray(n.yo), d: c.db.subarray(n.yo), y: n.y, h: c.hop, o: n.yo } : null; if (!c.poly) return { p: c.pitch, d: c.db, y: c.curve || c.pitch, h: c.hop, o: 0 }; const v = c.v && c.v.get(n.id); return v ? { p: v.p, d: v.d, y: n.y || v.p, h: v.h, o: v.at } : null; };
function head() {
  $('#cap').classList.toggle('armed', !!S.st.armed);
  $('#cap span').textContent = S.st.armed ? T('STOP CAPTURE', 'FERMA') : T('CAPTURE', 'CATTURA');
  $('#undo').disabled = !S.st.undo; $('#redo').disabled = !S.st.redo;
  const ab = $('#ab').children; ab[0].textContent = T('Original', 'Originale'); ab[1].textContent = T('Tuned', 'Intonata');
  ab[0].className = S.p.active > 0.5 ? '' : 'on'; ab[1].className = S.p.active > 0.5 ? 'on' : '';
  range($('#output'), S.p.output); $('#outv').textContent = (S.p.output > 0 ? '+' : '') + (+S.p.output).toFixed(1) + ' dB';
  $('#lang').textContent = IT ? 'EN' : 'IT';
}
function status() {
  let m = '';
  const st = S.st, er = { silent: T('Only silence arrived: is the voice before this plugin in the chain?', 'È arrivato solo silenzio: la voce passa da questo plugin?'), overflow: T('Too much audio at once: capture while playing, not while bouncing.', 'Troppo audio insieme: cattura in riproduzione, non durante il bounce.'), disk: T('Cannot write the take to disk.', 'Non riesco a scrivere la ripresa sul disco.') };
  if (S.msg && Date.now() < S.msgT) m = S.msg;
  else if (S.p.live > 0.5 && !st.armed) m = T('What comes in goes out tuned, right away. Takes are silent while LIVE is on.', 'Quello che entra esce subito intonato. Con LIVE acceso le riprese tacciono.');
  else if (st.armed) m = S.t.play ? T('Listening… ', 'Ascolto… ') + (st.capture || 0).toFixed(1) + ' s' : T('Press play in your DAW from where the part starts.', 'Premi play nella DAW da dove comincia la parte.');
  else if (st.busy) m = (st.progress || 0) < 1 && st.progress > 0 ? T('Reading the take… ', 'Leggo la ripresa… ') + Math.round(st.progress * 100) + '%' : T('Updating…', 'Aggiorno…');
  else if (st.error) m = er[st.error] || st.error;
  else if (S.t.host === false && S.got && !H.mock) m = T('Press play once: the plugin needs the DAW position.', 'Premi play una volta: al plugin serve la posizione della DAW.');
  if ($('#status').textContent !== m) $('#status').textContent = m;
}
function warn() {
  const miss = [...S.clips.values()].some(c => c.missing), w = $('#warn');
  const m = S.t.locked ? esc(T('Enter your email to use CORISTA.', 'Inserisci la tua email per usare CORISTA.')) : S.t.play && S.t.changed && S.p.active > 0.5 ? esc(T('The track has changed since the capture: capture this part again.', 'La traccia è cambiata dopo la cattura: cattura di nuovo questa parte.'))
    : miss ? esc(T('The audio of a take is missing on this computer. It is in the CORISTA folder of the project: if you received the project, show me where it is.', 'Su questo computer manca l\'audio di una ripresa. Sta nella cartella CORISTA del progetto: se hai ricevuto il progetto, dimmi dov\'è.')) +
      (H.pickFolder ? ` <button class="tx" data-x="plocate">${T('Find the takes…', 'Trova le riprese…')}</button>` : '') : '';
  if (w.dataset.m === m) return;
  w.dataset.m = m; w.style.display = m ? 'block' : 'none'; w.innerHTML = m;
}
$('#warn').addEventListener('click', e => act(e.target.dataset.x));
// dove CORISTA tiene riprese e MIDI: nel progetto della DAW, cosi' chi riceve il progetto ha anche questo lavoro
const short = p => { const a = String(p).split('/').filter(Boolean); return (a.length > 4 ? '…/' : '/') + a.slice(-4).join('/'); };
// riga in fondo: dove stanno riprese e MIDI, e i tasti in fila con l'icona; passandoci sopra si legge cosa fanno
const IC = {
  wav: '<path d="M2 8h1.5M5 5v6M8 2.5v11M11 5v6M13.5 8H14"/>',
  midi: '<rect x="2" y="3" width="12" height="10" rx="1.5"/><path d="M5.5 3v6M8 3v6M10.5 3v6"/>',
  show: '<path d="M2 4.5V12a1 1 0 0 0 1 1h10a1 1 0 0 0 1-1V6a1 1 0 0 0-1-1H8L6.5 3.5H3a1 1 0 0 0-1 1Z"/>',
  set: '<path d="M2 4.5V12a1 1 0 0 0 1 1h4M2 4.5a1 1 0 0 1 1-1h3.5L8 5h5a1 1 0 0 1 1 1v1.5"/><path d="m9.5 13.5 4-4-1.5-1.5-4 4V13.5Z"/>',
  auto: '<path d="M13 8a5 5 0 1 1-1.5-3.6M13 2.5v2.5h-2.5"/>',
};
const ib = (x, ic, t, tip) => `<button class="tx ib" data-x="${x}" data-tip="${esc(tip)}"><svg viewBox="0 0 16 16" width="14" height="14" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round">${IC[ic]}</svg>${t}</button>`;
function footHtml() {
  const p = S.proj, plug = p && p.plugin, here = plug && p.dir;
  const wav = ib('wav', 'wav', 'WAV', here ? T('Export the tuned part as a WAV file, into the Export folder of the project', 'Esporta la parte intonata come file WAV, nella cartella Export del progetto') : T('Export the tuned part as a WAV file', 'Esporta la parte intonata come file WAV'));
  const midi = ib('midi', 'midi', 'MIDI', here ? T('Export the notes as a MIDI file, into the MIDI folder of the project (the automatic MIDI there already follows every edit)', 'Esporta le note come file MIDI, nella cartella MIDI del progetto (lì il MIDI automatico segue già ogni ritocco)') : T('Export the notes as a MIDI file', 'Esporta le note come file MIDI'));
  let txt = '', more = '';
  if (plug) {
    const show = ib('preveal', 'show', T('Show', 'Mostra'), here ? T('Open the folder where CORISTA keeps the takes and MIDI of this project', 'Apre la cartella dove CORISTA tiene riprese e MIDI di questo progetto') : T('Open the CORISTA data folder, where the takes wait until the project is saved', 'Apre la cartella di CORISTA, dove le riprese aspettano che il progetto sia salvato'));
    const pick = H.pickFolder ? ib('pset', 'set', here ? T('Change…', 'Cambia…') : T('Choose…', 'Scegli…'), here ? T('Choose another folder (or the project file) for takes and MIDI', 'Scegli tu un\'altra cartella (o il file del progetto) per riprese e MIDI') : T('The project is not saved yet: choose where to keep takes and MIDI', 'Il progetto non è ancora salvato: scegli tu dove tenere riprese e MIDI')) : '';
    const auto = here && p.manual ? ib('pauto', 'auto', T('Automatic', 'Automatica'), T('Go back to the folder CORISTA finds by itself in the project', 'Torna alla cartella che CORISTA trova da solo nel progetto')) : '';
    more = show + pick + auto;
    txt = here ? `<span title="${esc(p.dir)}">${esc(T('Takes and MIDI in the project', 'Riprese e MIDI nel progetto'))}${p.manual ? esc(T(' (chosen by you)', ' (scelta da te)')) : ''}: <b>${esc(short(p.dir))}</b></span>`
      : `<span>${esc(p.daw === 'logic' ? T('Logic does not tell plugins where the project is: save it (Cmd+S) and CORISTA finds it. Until then takes and MIDI wait in the CORISTA data folder.', 'Logic non dice ai plugin dove sta il progetto: salvalo (Cmd+S) e CORISTA lo trova. Fino ad allora riprese e MIDI aspettano nella cartella di CORISTA.')
        : T('Project not saved yet (or not found): takes and MIDI wait in the CORISTA data folder and move into the project once you save it.', 'Progetto non ancora salvato (o non trovato): riprese e MIDI aspettano nella cartella di CORISTA e passano nel progetto appena lo salvi.'))}</span>`;
  }
  return `<div class="proj">${txt || '<span></span>'}<div class="row4">${wav}${midi}${more}</div></div>`;
}
const pickDir = t => H.pickFolder ? H.pickFolder(t) : Promise.resolve(null);
$('#cap').onclick = () => send({ type: 'capture', on: !S.st.armed });
$('#undo').onclick = () => send({ type: 'undo' }); $('#redo').onclick = () => send({ type: 'redo' });
$('#ab').onclick = e => { const v = e.target.dataset.v; if (v != null) { S.p.active = +v; send({ type: 'set', id: 'active', value: +v }); head(); } };
$('#output').oninput = e => { S.p.output = +e.target.value; send({ type: 'set', id: 'output', value: S.p.output }); head(); };
$('#output').onpointerdown = () => send({ type: 'begin', id: 'output' }); $('#output').onpointerup = () => send({ type: 'end', id: 'output' });
$('#output').ondblclick = () => { S.p.output = 0; send({ type: 'set', id: 'output', value: 0 }); head(); };
$('#lang').onclick = () => { IT = !IT; storeSet('lang', IT ? 'it' : 'en'); all(); };

// ---------------------------------------------------------------- dal vivo
const setP = (id, v) => { S.p[id] = v; send({ type: 'set', id, value: v }); liveUi(); };
function liveUi() {
  const on = S.p.live > 0.5, nm = [T('Natural', 'Naturale'), T('Modern', 'Moderno'), 'Hard'];
  if (document.body.classList.contains('live') !== on) { document.body.classList.toggle('live', on); V.dirty = true; side(); }
  $('#live').classList.toggle('on', on); $('#live').setAttribute('aria-pressed', on);
  [...$('#lstyle').children].forEach((b, i) => { b.textContent = nm[i]; b.className = Math.abs(S.p.speed - b.dataset.v) < 0.5 ? 'on' : ''; });
  for (const [id, f] of [['speed', v => Math.round(v) + ' ms'], ['amount', v => Math.round(v) + ' %']]) { const i = $('#' + id); range(i, S.p[id]); i.parentNode.querySelector('em').textContent = f(S.p[id]); }
  $('#lmsg2').textContent = T('Speed is how fast the voice reaches the note: 0 is the robotic effect. For the stage keep the DAW buffer at 128 samples or less.', 'Speed è la rapidità con cui la voce arriva sulla nota: 0 è l\'effetto robotico. Sul palco tieni il buffer della DAW a 128 campioni o meno.');
}
$('#live').onclick = () => { send({ type: 'begin', id: 'live' }); setP('live', S.p.live > 0.5 ? 0 : 1); send({ type: 'end', id: 'live' }); status(); };
$('#lstyle').onclick = e => { const v = e.target.dataset.v; if (v != null) setP('speed', +v); };
for (const id of ['speed', 'amount']) { const i = $('#' + id); i.oninput = () => setP(id, +i.value); i.onpointerdown = () => send({ type: 'begin', id }); i.onpointerup = () => send({ type: 'end', id }); i.ondblclick = () => setP(id, id === 'speed' ? 25 : 100); }

// ---------------------------------------------------------------- voce, strumento o accordi: vale per la ripresa che si sta guardando
// strumento: l'analisi va fino al Si grave del contrabbasso (31 Hz) o al Mi acuto del violino, e si sposta solo il centro
// della nota: vibrato, bending, glissati e portamenti restano come sono stati suonati
const INST = [['bass', 'Double bass, bass guitar', 'Contrabbasso, basso', 'Bass', 'Basso'], ['cello', 'Cello', 'Violoncello', 'Cello', 'Cello'], ['viola', 'Viola', 'Viola', 'Viola', 'Viola'],
  ['violin', 'Violin', 'Violino', 'Violin', 'Violino'], ['guitar', 'Guitar', 'Chitarra', 'Guitar', 'Chitarra'], ['winds', 'Winds and brass', 'Fiati e ottoni', 'Winds', 'Fiati'],
  ['other', 'Other instrument', 'Altro strumento', 'Other', 'Altro']];
const instName = k => { const i = INST.find(x => x[0] === k); return i ? T(i[3], i[4]) : ''; };  // nome corto, per il tasto
function modeUi() {
  const c = V.current(), m = $('#mode'); m.style.display = c && c.pitch ? 'flex' : 'none'; if (!c) { instMenu(false); return; }
  const b = m.children, inst = !c.poly && c.inst;
  b[0].textContent = T('Voice', 'Voce'); b[1].textContent = (inst ? instName(c.inst) : T('Instrument', 'Strumento')) + ' ▾'; b[2].textContent = T('Chords', 'Accordi');
  b[0].className = !c.poly && !inst ? 'on' : ''; b[1].className = inst ? 'on' : ''; b[2].className = c.poly ? 'on' : '';
}
function instMenu(on) {
  const d = $('#instm'), c = V.current();
  if (!on || !c) { d.classList.remove('on'); return; }
  const cur = !c.poly && c.inst, auto = c.want === -1;
  d.innerHTML = `<button data-i="" class="${auto ? 'on' : ''}">${T('Automatic', 'Automatico')}<small>${T('CORISTA recognises it', 'lo riconosce CORISTA')}</small></button><hr>`
    + INST.map(x => `<button data-i="${x[0]}" class="${!auto && cur === x[0] ? 'on' : ''}">${T(x[1], x[2])}</button>`).join('');
  d.classList.add('on');
}
const setMode = (c, m) => { S.sel.clear(); instMenu(false); send(Object.assign({ type: 'mode', clip: c.id }, m)); S.justCaptured = false; };
$('#mode').onclick = e => {
  const v = e.target.dataset.v, c = V.current(); if (v == null || !c) return;
  if (v === 'i') return instMenu(!$('#instm').classList.contains('on'));
  if (v === '1' ? !c.poly : c.poly || c.inst || c.want !== 0) setMode(c, v === '1' ? { poly: true } : { inst: '' });
};
$('#instm').onclick = e => { const b = e.target.closest('button'), c = V.current(); if (!b || !c) return; const k = b.dataset.i; if (k) setMode(c, { inst: k }); else setMode(c, { auto: true }); };
document.addEventListener('pointerdown', e => { if (!e.target.closest('#instm, #mode')) instMenu(false); });
$('#mode').onpointerover = e => showTip(e.target.dataset.v === 'i' ? T('Double bass, violin, guitar…: only the centre of each note moves, vibrato, bends and slides stay as played', 'Contrabbasso, violino, chitarra…: si sposta solo il centro della nota, vibrato, bending e glissati restano come suonati') : T('One note at a time, an instrument, or several notes together', 'Una nota per volta, uno strumento, o più note insieme'), $('#mode')); $('#mode').onpointerleave = () => hideTip();

// ---------------------------------------------------------------- assistente
const KN = [['strength', 'Strength', 0, 1, v => Math.round(v * 100) + ' %', () => T('How close each note gets to the scale', 'Quanto ogni nota si avvicina alla scala')],
  ['drift', 'Drift', 0, 1, v => Math.round(v * 100) + ' %', () => T('How much of the slow wandering of a held note stays', 'Quanto resta dell\'oscillare lento delle note tenute')],
  ['vibrato', 'Vibrato', 0, 1.5, v => Math.round(v * 100) + ' %', () => T('How much vibrato stays', 'Quanto vibrato resta')],
  ['glide', 'Glide', 2, 200, v => Math.round(v) + ' ms', () => T('How long the voice takes from one note to the next', 'Quanto tempo impiega la voce da una nota all\'altra')],
  ['level', 'Level', 0, 1, v => Math.round(v * 100) + ' %', () => T('Lifts quiet notes towards their neighbours; never lowers the voice', 'Alza le note deboli verso le vicine; non abbassa mai la voce')],
  ['timing', 'Timing', 0, 1, v => Math.round(v * 100) + ' %', () => T('Moves note starts towards the 1/16 grid of your DAW', 'Avvicina l\'inizio delle note alla griglia di 1/16 della DAW')]];
const kn = {};
for (const [id, name, a, b, f, tip] of KN) {
  const d = el('div', 'kn', `<span>${name}</span><em></em><input type="range" min="${a}" max="${b}" step="${(b - a) / 200}" aria-label="${name}">`), i = d.querySelector('input');
  d.onpointerenter = () => showTip(tip(), d); d.onpointerleave = hideTip;
  i.oninput = () => { S.st.style[id] = +i.value; range(i, i.value); d.querySelector('em').textContent = f(+i.value); };
  i.onchange = () => send({ type: 'assist', style: { [id]: +i.value }, run: S.clips.size > 0 });
  $('#knobs').append(d); kn[id] = { i, e: d.querySelector('em'), f };
}
function side() {
  const k = S.st.key;
  $('#hKey').textContent = T('KEY', 'TONALITÀ'); $('#hAi').textContent = T('ASSISTANT', 'ASSISTENTE');
  $('#root').innerHTML = [...Array(12)].map((_, i) => `<option value="${i}"${i === k.root ? ' selected' : ''}>${pc(i)}</option>`).join('');
  $('#scale').innerHTML = S.scales.map(s => `<option value="${s.key}"${s.key === k.scale ? ' selected' : ''}>${s.name}</option>`).join('');
  $('#keys').innerHTML = [...Array(12)].map((_, i) => `<button data-i="${i}" aria-label="${pc(i)}" aria-pressed="${!!inScale(i)}" class="${inScale(i) ? 'on' : ''}${i === k.root ? ' rt' : ''}"><u style="height:${Math.round(100 * (k.hist[i] || 0))}%"></u><span>${pc(i).length > 1 && pc(i).includes('♯') ? '♯' : pc(i)}</span></button>`).join('');
  const g = k.guesses && k.guesses[0], sc = g && S.scales.find(s => s.key === g.scale);
  $('#keymsg').textContent = !g || !sc ? '' : `${pc(g.root)} ${sc.name}, ` + (g.conf > 0.6 ? T('sure', 'sicura') : g.conf > 0.35 ? T('likely', 'probabile') : T('uncertain, please check', 'incerta, controllala'));
  $('#keymsg').style.color = g && g.conf <= 0.35 ? 'var(--am)' : '';
  const lv = S.p.live > 0.5 && !S.clips.size, off = lv && g && (!k.known || g.root !== k.root || g.scale !== k.scale);  // dal vivo la tonalita' si propone, non si cambia da sola
  $('#autokey').textContent = off ? T('Use it', 'Usa') : T('Detect', 'Riconosci'); $('#autokey').classList.toggle('on', !!k.auto && !lv); $('#autokey').disabled = lv && !g;
  if (lv && !g && !k.known) $('#keymsg').textContent = T('Nearest semitone until you choose a key. Sing a few seconds and I suggest one.', 'Semitono più vicino finché non scegli la tonalità. Canta qualche secondo e te la propongo.');
  const gt = g ? Math.round(g.tuning || 0) : 0, tb = $('#tuning'), on = Math.abs(k.tuning) > 0.5;
  tb.style.display = on || Math.abs(gt) >= 12 ? 'block' : 'none';
  const cc = V.current(), part = cc && (cc.poly || cc.inst), kt = `${k.tuning > 0 ? '+' : ''}${Math.round(k.tuning)}`, gs = `${gt > 0 ? '+' : ''}${gt}`;  // strumento o accordi: non e' una voce
  tb.textContent = on ? (part ? T(`Following the part's tuning at ${kt} cents. Back to 440 Hz`, `Seguo l'accordatura della parte a ${kt} centesimi. Torna a 440 Hz`) : T(`Following the voice at ${kt} cents. Back to 440 Hz`, `Seguo la voce a ${kt} centesimi. Torna a 440 Hz`))
    : part ? T(`The whole part sits ${gs} cents off 440 Hz. Follow its tuning instead`, `Tutta la parte sta a ${gs} centesimi da 440 Hz. Segui la sua accordatura`) : T(`The whole voice sits ${gs} cents off 440 Hz. Follow it instead`, `Tutta la voce sta a ${gs} centesimi da 440 Hz. Segui la voce`);
  tb.onclick = () => send({ type: 'key', tuning: on ? 0 : gt });
  const nm = { natural: T('Natural', 'Naturale'), modern: T('Modern', 'Moderno'), hard: 'Hard' };
  for (const b of $('#style').children) { b.textContent = nm[b.dataset.k]; b.className = b.dataset.k === S.st.style.key ? 'on' : ''; }
  for (const [id] of KN) if (S.st.style[id] != null && document.activeElement !== kn[id].i) { range(kn[id].i, S.st.style[id]); kn[id].e.textContent = kn[id].f(S.st.style[id]); }
  const r = S.st.report, n = S.sel.size;
  $('#run').textContent = n ? T(`Tune ${n} selected`, `Intona ${n} selezionate`) : T('Tune everything', 'Intona tutto');
  $('#run').disabled = !S.clips.size;
  $('#report').innerHTML = r ? T(`<b>${r.moved}</b> notes tuned, <b>${r.kept}</b> already fine. Average error from <b>${Math.round(r.before)}</b> to <b>${Math.round(r.after)}</b> cents.`,
    `<b>${r.moved}</b> note intonate, <b>${r.kept}</b> già a posto. Scarto medio da <b>${Math.round(r.before)}</b> a <b>${Math.round(r.after)}</b> centesimi.`)
    + (k.speech ? `<div class="sp">${T('This sounds more spoken than sung: the key is a guess. Check it before trusting the tuning.', 'Qui la voce è più parlata che cantata: la tonalità è un\'ipotesi. Controllala prima di fidarti.')}</div>` : '') : T('After a capture the assistant finds the key and tunes every note. You then adjust only what you want.', 'Dopo la cattura l\'assistente trova la tonalità e intona ogni nota. Poi ritocchi solo quello che vuoi.');
  const d = doubts().length; $('#check').style.display = d ? 'flex' : 'none'; $('#check span').textContent = d === 1 ? T('1 note to check', '1 nota da controllare') : d + T(' notes to check', ' note da controllare');
  head(); status(); layout(); modeUi();
}
function doubts() { const r = []; for (const c of S.clips.values()) for (const n of vis(c)) if (n.f & fAuto && !n.k) r.push({ c, n }); return r.sort((a, b) => a.c.start + a.n.os - b.c.start - b.n.os); }
let di = -1;
$('#check').onclick = e => check(+e.target.dataset.d);
function check(s) { const l = doubts(); if (!s || !l.length) return; di = ((di + s) % l.length + l.length) % l.length; const { c, n } = l[di]; S.sel = new Set([key(c.id, n.id)]); V.show(c.start + n.os, n.t); V.listen([{ c, n }]); side(); insp(); };
const picks = () => selected().map(({ c, n }) => ({ clip: c.id, id: n.id }));
$('#style').onclick = e => { const k = e.target.dataset.k; if (k) send({ type: 'assist', style: { key: k }, run: S.clips.size > 0 }); };
$('#run').onclick = () => S.sel.size ? send({ type: 'assist', notes: picks(), unlock: true }) : send({ type: 'assist' });
$('#root').onchange = e => send({ type: 'key', root: +e.target.value, scale: S.st.key.scale }); $('#scale').onchange = e => send({ type: 'key', scale: e.target.value });
$('#autokey').onclick = () => send({ type: 'key', auto: true });
$('#keys').onclick = e => { const b = e.target.closest('button'); if (!b) return; const i = ((+b.dataset.i - S.st.key.root) % 12 + 12) % 12; send({ type: 'key', mask: S.st.key.mask ^ (1 << i) }); };

// ---------------------------------------------------------------- ritocchi
const CT = [['t', 'Pitch', -100, 100, 1], ['dr', 'Drift', 0, 2, .01], ['vb', 'Vibrato', 0, 2.5, .01], ['fm', 'Formant', -12, 12, .1], ['g', 'Gain', -24, 18, .1], ['gl', 'Glide', 2, 300, 1]];
let inspKey = '';
function insp() {
  const l = selected(), box = $('#insp');
  if (box.querySelector('input:active')) return;
  if (!l.length) {
    inspKey = ''; box.innerHTML = `<div class="legend"><span><i style="background:var(--ivory)"></i>${T('as sung', 'come cantata')}</span><span><i style="background:var(--co)"></i>${T('tuned by the assistant', 'intonata dall\'assistente')}</span><span><i style="background:var(--li)"></i>${T('yours: the assistant leaves it alone', 'tua: l\'assistente non la tocca')}</span><span><i style="background:var(--am)"></i>${T('to check', 'da controllare')}</span>
      <span>${V.current() && V.current().poly ? T('Every note of the chord moves on its own. Double-click an empty spot to add a note the assistant missed, Delete to remove one that is not there.', 'Ogni nota dell\'accordo si muove da sola. Doppio clic nel vuoto: aggiungi una nota sfuggita. Canc: togli una nota che non c\'è.') : T('Drag a note up or down to tune it, its ends to change timing. Double-click to snap it.', 'Trascina una nota in su o in giù per intonarla, i bordi per il tempo. Doppio clic: sulla scala.')}</span></div>
      ` + footHtml();
    return;
  }
  const n = l[0].n, one = l.length === 1, k = l.map(x => key(x.c.id, x.n.id)).join() + IT;
  if (k !== inspKey) {
    inspKey = k;
    box.innerHTML = `<div class="who"><b></b><span></span></div>` + CT.map(([id, nm, a, b, s]) => `<label class="ctl"><div><span>${nm}</span><em></em></div><input type="range" data-id="${id}" min="${a}" max="${b}" step="${s}" aria-label="${nm}"></label>`).join('') +
      `<div class="acts"><button class="tx" data-x="play">▶</button><button class="tx" data-x="snap">${T('Snap', 'Alla scala')}</button>${one ? `<button class="tx" data-x="split">${T('Split', 'Dividi')}</button>` : `<button class="tx" data-x="merge">${T('Join', 'Unisci')}</button>`}<button class="tx" data-x="mute">Mute</button>${l[0].c.poly || n.cp ? `<button class="tx" data-x="del">${T('Remove', 'Togli')}</button>` : ''}<button class="tx" data-x="reset">${T('As sung', 'Come cantata')}</button></div>`;
  }
  const off = n.t - tune(), c = Math.round((off - Math.round(off)) * 100);
  box.querySelector('.who b').textContent = one ? noteName(off) : l.length + T(' notes', ' note');
  box.querySelector('.who span').textContent = one ? (c ? (c > 0 ? '+' : '') + c + ' cent · ' : '') + (n.cp ? T('copy of ', 'copia di ') : T('sung ', 'cantata ')) + noteName(n.c - tune()) + ' ' + ((x => (x > 0 ? '+' : '') + x)(Math.round((n.c - tune() - Math.round(n.c - tune())) * 100))) : T('edited together', 'cambiano insieme');
  for (const i of box.querySelectorAll('input')) { const id = i.dataset.id; show(i, id === 't' ? c : n[id]); }
  box.querySelector('[data-x=mute]').classList.toggle('on', !!n.m);
}
function show(i, v) { range(i, v); const id = i.dataset.id; i.parentNode.querySelector('em').textContent = id === 't' ? (v > 0 ? '+' : '') + Math.round(v) + ' ct' : id === 'dr' || id === 'vb' ? Math.round(v * 100) + ' %' : id === 'gl' ? Math.round(v) + ' ms' : (v > 0 ? '+' : '') + (+v).toFixed(1) + (id === 'g' ? ' dB' : ' st'); }
$('#insp').addEventListener('input', e => show(e.target, +e.target.value));
$('#insp').addEventListener('change', e => {
  const id = e.target.dataset.id, v = +e.target.value, l = selected(); if (!id) return;
  edit(l, n => id === 't' ? { t: Math.round(n.t - tune()) + tune() + v / 100 } : { [id]: v });
  if (l.length === 1) V.listenSoon(l);
});
$('#insp').addEventListener('dblclick', e => { const id = e.target.dataset.id; if (id) edit(selected(), n => ({ [id]: id === 't' ? Math.round(n.t - tune()) + tune() : id === 'dr' || id === 'vb' ? 1 : id === 'gl' ? 60 : 0 })); });
$('#insp').addEventListener('click', e => act(e.target.dataset.x));
function act(x) {
  const l = selected();
  if (x === 'wav' || x === 'midi') return send({ type: 'export', kind: x });
  if (x === 'preveal') return send({ type: 'project', action: 'reveal' });
  if (x === 'pauto') return send({ type: 'project', action: 'auto' });
  if (x === 'pset') return pickDir(T('Choose the project folder (or the project file): CORISTA will keep takes and MIDI there', 'Scegli la cartella del progetto (o il file del progetto): CORISTA ci terrà riprese e MIDI')).then(d => { if (d) send({ type: 'project', action: 'set', dir: d }); });
  if (x === 'plocate') return pickDir(T('Choose the folder of the project you received: CORISTA looks for its takes inside', 'Scegli la cartella del progetto che hai ricevuto: CORISTA ci cerca le sue riprese')).then(d => { if (d) send({ type: 'project', action: 'locate', dir: d }); });
  if (!l.length) return;
  if (x === 'play') V.listen(l);
  else if (x === 'snap') { edit(l, n => ({ t: nearestInScale(n.t) })); V.listenSoon(l); }
  else if (x === 'mute') { const m = l[0].n.m ? 0 : 1; edit(l, () => ({ m })); }
  else if (x === 'del') {  // la nota sparisce (torna con annulla): accordi e copie si tolgono, una nota cantata si spegne e non si vede
    for (const id of new Set(l.map(q => q.c.id))) { const c = S.clips.get(id), m = l.filter(q => q.c.id === id), go = m.filter(q => c.poly || q.n.cp), off = m.filter(q => !c.poly && !q.n.cp); if (go.length) send({ type: 'del', clip: id, ids: go.map(q => q.n.id) }); if (off.length) edit(off, () => ({ m: 1, x: 1 })); for (const q of m) S.sel.delete(key(id, q.n.id)); }
    side(); insp();
  }
  else if (x === 'reset') send({ type: 'reset', notes: picks() });
  else if (x === 'merge') { for (const id of new Set(l.map(q => q.c.id))) send({ type: 'merge', clip: id, ids: l.filter(q => q.c.id === id).map(q => q.n.id) }); S.sel.clear(); insp(); }
  else if (x === 'split' && l.length === 1) { const { c, n } = l[0], o = V.mouseT != null && V.mouseT - c.start > n.os && V.mouseT - c.start < n.oe ? V.mouseT - c.start : (n.os + n.oe) / 2; send({ type: 'split', clip: c.id, id: n.id, at: n.s + (o - n.os) * (n.e - n.s) / (n.oe - n.os) }); }
}

// ---------------------------------------------------------------- varie
function showTip(t, at) { const d = $('#tip'), r = at.getBoundingClientRect(); d.textContent = t; d.style.display = 'block'; d.style.left = clamp(r.right + 8, 6, innerWidth - d.offsetWidth - 6) + 'px'; d.style.top = clamp(r.top, 6, innerHeight - d.offsetHeight - 6) + 'px'; }
function hideTip() { const d = $('#tip'); d.style.display = 'none'; d.classList.remove('up'); }
// spiegazione sopra il tasto, che puo' andare a capo (i tasti in fondo alla finestra)
function tipAbove(t, at) { const d = $('#tip'), r = at.getBoundingClientRect(); d.textContent = t; d.classList.add('up'); d.style.display = 'block'; d.style.left = clamp(r.left + r.width / 2 - d.offsetWidth / 2, 6, innerWidth - d.offsetWidth - 6) + 'px'; d.style.top = Math.max(6, r.top - d.offsetHeight - 8) + 'px'; }
document.addEventListener('pointerover', e => { const b = e.target.closest && e.target.closest('[data-tip]'); if (b) tipAbove(b.dataset.tip, b); });
document.addEventListener('pointerout', e => { const b = e.target.closest && e.target.closest('[data-tip]'); if (b && !b.contains(e.relatedTarget)) hideTip(); });
function layout() {
  const e = $('#empty'), has = [...S.clips.values()].some(c => c.ready || c.pitch);
  e.style.display = has ? 'none' : 'flex';
  const h = T(`<h2>Let the assistant hear the part</h2><ol><li>Press <b>CAPTURE</b></li><li>Press <b>play</b> in your DAW and let it run</li><li>Press <b>stop</b>: it comes back tuned, and you adjust it</li></ol><p>A voice, a guitar, a piano: single notes or full chords. You can also drop an audio file here.<br>Singing into a microphone? Press <b>LIVE</b>.</p>`,
    `<h2>Fai ascoltare la parte all'assistente</h2><ol><li>Premi <b>CATTURA</b></li><li>Premi <b>play</b> nella DAW e falla scorrere</li><li>Premi <b>stop</b>: torna intonata, e tu la ritocchi</li></ol><p>Una voce, una chitarra, un pianoforte: note singole o accordi. Puoi anche trascinare qui un file audio.<br>Canti nel microfono? Premi <b>LIVE</b>.</p>`);
  if (e.dataset.h !== h) { e.dataset.h = h; e.innerHTML = h; }
  $('#drop').textContent = T('Drop it: it starts at the playhead', 'Lascia qui il file: parte dal punto di lettura');
  $('#follow').textContent = T('Follow', 'Segui');
}
const MOD = /Mac/.test(navigator.platform) ? '⌘' : 'Ctrl+';
const HELP = () => [
  [MOD + 'A', T('select all', 'seleziona tutto')], [T('Shift/', 'Maiusc/') + MOD + T('click', 'clic'), T('add to the selection; drag on empty space to box-select', 'aggiungi alla selezione; trascina nel vuoto per selezionare un gruppo')], ['← →', T('previous or next note (Shift: extend)', 'nota prima o dopo (Maiusc: allarga la selezione)')], ['Esc', T('select nothing, stop listening', 'deseleziona, ferma l\'ascolto')],
  [MOD + 'C  ' + MOD + 'X  ' + MOD + 'V', T('copy, cut, paste at the cursor', 'copia, taglia, incolla al cursore')], [MOD + 'D', T('duplicate right after', 'duplica subito dopo')], [T('Click', 'Clic'), T('on empty space or on the ruler: puts the cursor there', 'nel vuoto o sul righello: mette lì il cursore')], [T('Delete', 'Canc'), T('remove the selected notes (undo brings them back)', 'togli le note selezionate (annulla le riporta)')], [MOD + 'Z  ⇧' + MOD + 'Z', T('undo, redo', 'annulla, ripeti')],
  ['↑ ↓', T('one semitone (Shift: 10 cents, ', 'un semitono (Maiusc: 10 centesimi, ') + MOD + T(': an octave)', ': un\'ottava)')], ['Alt + ← →', T('move by 10 ms (Shift: 1/16)', 'sposta di 10 ms (Maiusc: 1/16)')], ['Alt', T('while dragging: off the scale', 'mentre trascini: fuori scala')], [T('Shift', 'Maiusc'), T('while dragging: move in time', 'mentre trascini: sposta nel tempo')], [T('Double-click', 'Doppio clic'), T('snap to the scale; on empty space in chords: add a note', 'sulla scala; nel vuoto, negli accordi: aggiungi una nota')],
  ['Q  R', T('snap to scale, as sung', 'sulla scala, come cantata')], ['S  J  M', T('split, join, mute', 'dividi, unisci, mute')], [T('Enter', 'Invio'), H.app ? T('listen to the selection, or from the cursor (stopped)', 'ascolta la selezione, o dal cursore (a trasporto fermo)') : T('listen to the selection, or from the cursor (DAW stopped)', 'ascolta la selezione, o dal cursore (DAW ferma)')], [T('Space', 'Spazio'), H.app ? T('play and pause', 'play e pausa') : T('play and stop of your DAW', 'play e stop della DAW')], ['N', T('next note to check (Shift: previous)', 'prossima nota da controllare (Maiusc: precedente)')], ['B', T('original or tuned', 'originale o intonata')],
  ['F  Z', H.app ? T('follow the playhead, zoom on the selection', 'segui la lettura, zoom sulla selezione') : T('follow the DAW, zoom on the selection', 'segui la DAW, zoom sulla selezione')], [MOD + '+  ' + MOD + '−  ' + MOD + '0', T('zoom, show everything', 'zoom, mostra tutto')]];
// un menu o un pulsante appena usato non si tiene la tastiera: le scorciatoie tornano subito all'editor
addEventListener('change', e => { if (e.target.tagName === 'SELECT') e.target.blur(); });
addEventListener('click', e => { const b = e.detail > 0 && !document.querySelector('.ovl') && e.target.closest && e.target.closest('button'); if (b) b.blur(); });
$('#helpb').onclick = () => {
  const d = el('div', 'ovl'), c = el('div', 'acard keys', `<button class="x">✕</button><h2>${T('Shortcuts', 'Scorciatoie')}</h2><table>${HELP().map(([a, b]) => `<tr><th>${a}</th><td>${b}</td></tr>`).join('')}</table>`);
  d.append(c); document.body.append(d); c.querySelector('.x').onclick = () => d.remove(); d.onpointerdown = e => { if (e.target === d) d.remove(); };
  if (window.FCPGuide) {  // la guida a riquadri della prima apertura (guide.js)
    const g = el('button', 'tx', T('Open the guide', 'Apri la guida')); g.style.marginTop = '12px';
    g.onclick = () => { d.remove(); FCPGuide.open(); }; c.append(g);
  }
};
function all() { document.documentElement.lang = IT ? 'it' : 'en'; inspKey = ''; side(); insp(); liveUi(); if (window.V) V.dirty = true; }
