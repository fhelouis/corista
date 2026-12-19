// FCP CORISTA - finto motore per provare l'interfaccia nel browser (nel plugin non si usa: window.corista esiste gia').
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
'use strict';
window.coristaMock = () => {
  let pid = 0, live = /live/.test(location.hash);
  if (/live/.test(location.hash)) location.hash += location.hash.includes('empty') ? '' : '-empty';
  const ls = [], emit = e => { for (const f of ls) f(e); };
  const SC = [['major', 'Major', 2741], ['minor', 'Minor', 1453], ['harmonic', 'Harmonic minor', 2477], ['dorian', 'Dorian', 1709], ['majpent', 'Major pentatonic', 661], ['chromatic', 'Chromatic', 4095]].map(([key, name, mask]) => ({ key, name, mask }));
  const hop = 0.005, src = [[57.3, .5, 0], [59.2, .35, 0], [60.7, .3, 0], [61.8, .9, .12], [64.25, .4, 0], [63.6, .25, 0], [61.7, .45, 0], [60.2, 1.1, .3], [66.2, .35, 0], [65.3, .4, 0], [64.4, .3, 0], [61.5, .5, 0], [59.3, 1.2, 0]];
  let t = 0.5, notes = []; src.forEach(([c, d, g], i) => { notes.push({ id: i + 1, s: t, e: t + d, os: t, oe: t + d, c, t: c, dr: 1, vb: 1, fm: 0, g: 0, gl: 60, m: 0, k: 0, f: 0, cf: 1 }); t += d + g; });
  const len = t + .5, N = Math.floor(len / hop), p = new Int16Array(N), db = new Int8Array(N).fill(-90);
  notes.forEach((n, j) => { for (let i = Math.ceil(n.s / hop); i < n.e / hop; i++) { const u = i * hop - n.s, d = n.e - n.s, q = notes[j - 1], leg = q && n.s - q.e < .01; let m = n.c + .22 * Math.sin(u * 34) * Math.min(1, u / .25) + .15 * Math.sin(u * 4 + j) - (leg ? (n.c - q.c) * .5 * Math.exp(-u / .02) : .9 * Math.exp(-u / .03)); p[i] = Math.round(m * 100); db[i] = Math.round(-12 - 9 * Math.abs(u / d - .4) - (leg ? 0 : 25 * Math.exp(-u / .02)) - 25 * Math.exp((u - d) / .03)); } });
  const key = { root: 9, scale: 'minor', mask: 1453, tuning: 0, auto: true, known: !/live/.test(location.hash), speech: false, guesses: [{ root: 9, scale: 'minor', conf: .82 }], hist: [.7, 0, .8, .1, .9, .3, 0, .2, 0, 1, 0, .5] };
  let style = { key: 'natural', strength: .8, drift: .6, vibrato: 1, glide: 70, tolerance: 10, level: 0, timing: 0 }, has = !/empty/.test(location.hash), undo = [], redo = [], armed = false, report = null;
  const b64 = a => { const u = new Uint8Array(a.buffer); let s = ''; for (const v of u) s += String.fromCharCode(v); return btoa(s); };
  const inS = m => (key.mask >> (((m - key.root) % 12 + 12) % 12)) & 1;
  const run = ids => { let mv = 0, kp = 0, d = 0; for (const n of notes) { if (n.k && !ids || ids && !ids.includes(n.id)) continue; let b = 0, bd = 9; for (let m = 40; m < 90; m++) if (inS(m) && Math.abs(m - n.c) < bd) { bd = Math.abs(m - n.c); b = m; } n.k = 0; n.f = bd > .45 ? 1 : 0; if (n.f) d++; if (bd < .1) kp++; else mv++; n.t = n.c + (b - n.c) * style.strength; n.dr = style.drift; n.vb = style.vibrato; n.gl = style.glide; } report = { total: notes.length, moved: mv, kept: kp, doubt: d, before: 31, after: 7 }; };
  const curve = () => { const c = new Int16Array(p); for (const n of notes) for (let i = Math.ceil(n.s / hop); i < n.e / hop; i++) { const u = i * hop - n.s; c[i] = Math.round(100 * (n.t + (p[i] / 100 - n.c - .22 * Math.sin(u * 34)) * n.dr + .22 * Math.sin(u * 34) * n.vb)); } return c; };
  const st = () => emit({ type: 'state', armed, busy: false, progress: 1, capture: 0, error: '', undo: undo.length, redo: redo.length, key, style, ...(report ? { report } : {}) });
  const ns = () => { if (CH) { emit({ type: 'notes', id: 1, notes: notes.map(ny) }); return st(); } emit({ type: 'notes', id: 1, notes: notes.map(cy), curve: b64(curve()) }); st(); };
  const CH = /chords/.test(location.hash), vs = [];
  if (CH) {  // quattro accordi
    notes = []; let id = 1; [[43, 59.32, 62, 66.9], [40, 55, 58.72, 64], [48, 55, 60.35, 64], [50, 56.7, 62, 66.1]].forEach((c, k) => c.forEach((m, i) => { const s = 0.5 + k * 1.4 + i * .012, e = s + 1.25; notes.push({ id, s, e, os: s, oe: e, c: m, t: m, dr: 1, vb: 1, fm: 0, g: 0, gl: 60, m: 0, k: 0, f: 0, cf: 1 }); const at = Math.floor(s / hop), n = Math.floor((e - s) / hop), p = new Int16Array(n), d = new Int8Array(n); for (let j = 0; j < n; j++) { p[j] = Math.round(100 * (m + .06 * Math.exp(-j / 12) + .015 * Math.sin(j / 9))); d[j] = Math.round(-24 - i * 2 - j * .09 - 30 * Math.exp(-j / 1.5)); } vs.push({ id, at, hop, p, d }); id++; }));
  }
  const ny = n => { const v = vs.find(q => q.id === n.id); return v ? { ...n, y: b64(v.p.map(x => Math.round(100 * (n.t + (x / 100 - n.c) * n.dr)))) } : { ...n }; };
  const cy = n => { if (!n.cp) return { ...n }; const a = Math.floor(n.s / hop), c = new Int16Array(Math.ceil(n.e / hop) + 1 - a); for (let i = 0; i < c.length; i++) c[i] = p[a + i] > 0 ? Math.round(p[a + i] + 100 * (n.t - n.c)) : 0; return { ...n, yo: a, y: b64(c) }; };
  // #bass: ripresa riconosciuta come contrabbasso
  let I = /bass/.test(location.hash) ? 'bass' : '', W = -1;
  const full = () => { emit({ type: 'clips', clips: has ? [{ id: 1, start: 4, len, ready: true, want: W, inst: I }] : [] }); if (has) { emit({ type: 'clip', id: 1, start: 4, len, hop, poly: CH, inst: I, pitch: b64(p), db: b64(db) }); if (CH) emit({ type: 'voices', id: 1, v: vs.map(v => ({ ...v, p: b64(v.p), d: b64(v.d) })) }); ns(); } st(); };
  run();
  const save = () => { undo.push(JSON.stringify(notes)); redo = []; };
  return {
    mock: true,
    pickFolder: async () => null,  // come il plugin: Cambia… e Trova le riprese si vedono
    onEvent: f => { ls.push(f); setTimeout(() => { emit({ type: 'params', values: { active: 1, output: 0, live: /live/.test(location.hash) ? 1 : 0, speed: 25, amount: 100 } }); emit({ type: 'scales', scales: SC }); emit({ type: 'project', plugin: true, dir: /noproj/.test(location.hash) ? '' : '/Users/voi/Music/Canzone Project/Samples/Processed/CORISTA', file: '', daw: 'live', how: 'open', manual: /manual/.test(location.hash), midi: '' }); emit({ type: 't', pos: 5.2, play: false, host: true, bpm: 96, beat0: 0 }); full(); }, 0);
      // #play: la DAW suona, con un cambio di tempo e di metro
      if (/play/.test(location.hash)) { let t0 = performance.now(); const at = t => t < 6 ? { bpm: 96, ppq: t * 1.6, sig: [4, 4], bar: Math.floor(t * 1.6 / 4) * 4 } : { bpm: 72, ppq: 9.6 + (t - 6) * 1.2, sig: t < 6.34 ? [4, 4] : [3, 4], bar: t < 6.34 ? 8 : 10 + Math.floor((t - 6.3333) * 1.2 / 3) * 3 }; setInterval(() => { let t = 3.5 + (performance.now() - t0) / 1000; const on = t < 12.5; if (!on) t = 12.5; t = Math.floor(t / .046) * .046; emit({ type: 't', pos: t, play: on, host: true, beat0: 0, loop: [8, 16], ...at(t) }); }, 33); }
      let q = 0; setInterval(() => { if (!live) return; q += .033; const m = [57.3, 60.7, 62.2, 63.75, 61.8, 59.2][Math.floor(q / .9) % 6], u = q % .9, s = u > .78 ? 0 : m + .2 * Math.sin(q * 34) * Math.min(1, u * 3) - .8 * Math.exp(-u / .05); emit({ type: 't', pos: 5.2, play: false, host: true, bpm: 96, beat0: 0, sung: s, tuned: s ? Math.round(m) + .02 * Math.sin(q * 30) : 0, delay: 3.4 }); }, 33); },
    send: async c => {
      if (c.type === 'set' && c.id === 'live') live = c.value > .5;
      if (c.type === 'mode' && !CH) { W = c.auto ? -1 : 0; I = c.auto ? (/bass/.test(location.hash) ? 'bass' : '') : c.inst || ''; full(); }
      if (c.type === 'del') { save(); notes = notes.filter(n => !c.ids.includes(n.id)); ns(); }
      if (c.type === 'paste') { save(); const f = Math.min(...c.notes.map(n => n.os)), ids = []; for (const n of c.notes) { const os = n.os - f + c.at; if (os > len - .05) continue; const id = 1000 + ++pid; ids.push(id); notes.push({ ...n, id, os, oe: Math.min(len, n.oe - f + c.at), cp: 1, k: 1, f: 0, m: 0 }); const v = vs.find(q => q.id === n.id); if (v) vs.push({ ...v, id }); } if (CH) emit({ type: 'voices', id: 1, v: vs.map(v => ({ ...v, p: b64(v.p), d: b64(v.d) })) }); ns(); emit({ type: 'pasted', clip: 1, ids }); }
      if (c.type === 'edit') { save(); for (const x of c.notes) { const n = notes.find(q => q.id === x.id); Object.assign(n, x, { k: 1, f: 0 }); } ns(); }
      else if (c.type === 'assist') { if (c.style) { if (c.style.key) Object.assign(style, { natural: { strength: .8, drift: .6, vibrato: 1, glide: 70 }, modern: { strength: .95, drift: .3, vibrato: .9, glide: 45 }, hard: { strength: 1, drift: 0, vibrato: .08, glide: 4 } }[c.style.key]); Object.assign(style, c.style); } if (c.run !== false) { save(); run(c.notes && c.notes.map(x => x.id)); } ns(); }
      else if (c.type === 'key') { if (c.root != null) key.root = c.root; if (c.scale) { key.scale = c.scale; key.mask = SC.find(s => s.key === c.scale).mask; } if (c.mask) key.mask = c.mask; key.auto = !!c.auto; save(); run(); ns(); }
      else if (c.type === 'undo' && undo.length) { redo.push(JSON.stringify(notes)); notes = JSON.parse(undo.pop()); ns(); } else if (c.type === 'redo' && redo.length) { undo.push(JSON.stringify(notes)); notes = JSON.parse(redo.pop()); ns(); }
      else if (c.type === 'reset') { save(); for (const n of notes) if (!c.notes || c.notes.some(x => x.id === n.id)) Object.assign(n, { t: n.c, dr: 1, vb: 1, fm: 0, g: 0, m: 0, os: n.s, oe: n.e, f: 0, k: 1 }); ns(); }
      else if (c.type === 'capture') { if (armed && !c.on) has = true; armed = c.on; st(); if (has && !armed) full(); }
      (window.__log = window.__log || []).push(c);
    }
  };
};
