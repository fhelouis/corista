// FCP CORISTA - disegno e mouse dell'editor. Tempo in secondi della timeline, altezza in semitoni MIDI.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
'use strict';
// Battute della DAW. Ogni ancora dice: al secondo t siamo al quarto b, tempo bpm, metro n/d, battuta cominciata al quarto bar.
// Si imparano mentre la DAW suona (cambi di tempo e di metro compresi) e si salvano nel progetto.
const TM = {
  a: [], dirty: false, last: -1e9,
  learn(e) {
    if (!(e.bpm > 0)) return;
    if (!e.play || e.ppq == null) {  // ancora mai suonato: intanto vale il tempo che la DAW dice adesso
      if (!this.a.length || this.a[0].tmp) { const [n, d] = e.sig || [4, 4]; this.a = [{ t: e.ppq == null ? e.beat0 || 0 : e.pos, b: e.ppq || 0, bpm: e.bpm, n, d, bar: e.ppq == null ? 0 : e.bar || 0, tmp: 1 }]; }
      return;
    }
    const cont = e.pos > this.last && e.pos - this.last < 0.5; this.last = e.pos;
    if (this.a.length && this.a[0].tmp) this.a = [];
    const [n, d] = e.sig || [4, 4], a = this.a; let i = a.length - 1; while (i >= 0 && a[i].t > e.pos + 1e-6) i--;
    const c = a[i < 0 ? 0 : i], same = c && Math.abs(c.b + (e.pos - c.t) * c.bpm / 60 - e.ppq) < 0.03 && c.n === n && c.d === d && Math.abs(c.bpm - e.bpm) < 0.002 * e.bpm;
    if (same) { if (i < 0) Object.assign(a[0], { t: e.pos, b: e.ppq, bar: e.bar }); return; }
    const w = { t: e.pos, b: e.ppq, bpm: e.bpm, n, d, bar: e.bar || 0 };
    if (a.length === 1 && !cont) a.length = 0, i = -1;  // tempo del brano cambiato nella DAW: vale ovunque
    if (i >= 0 && e.pos - a[i].t < 0.15) a[i] = w; else a.splice(i + 1, 0, w);
    if (a.length > 600) a.splice(0, a.length - 600);
    this.dirty = true;
  },
  at(t) { const a = this.a; let i = a.length - 1; while (i > 0 && a[i].t > t) i--; return i; },
  beat(t) { const c = this.a[this.at(t)]; return c.b + (t - c.t) * c.bpm / 60; },
  time(b) { const a = this.a; let i = a.length - 1; while (i > 0 && a[i].b > b) i--; return a[i].t + (b - a[i].b) * 60 / a[i].bpm; },
  bars() { let p = null, k = 0; return this.a.map(c => { const len = 4 * c.n / c.d; k = p ? k + Math.round((c.bar - p.bar) / (4 * p.n / p.d)) : Math.round(c.bar / len) + 1; p = c; return k; }); },  // numero della battuta di ogni ancora
  label(t) { const i = this.at(t), c = this.a[i], len = 4 * c.n / c.d, q = this.beat(t) - c.bar + 1e-6, k = Math.floor(q / len); return (this.bars()[i] + k) + '.' + (Math.floor((q - k * len) / (4 / c.d)) + 1); },
  // righe fra x0 e x1 secondi: [t, forza 0..2, etichetta]
  lines(x0, x1, pps) {
    const r = [], a = this.a, nb = this.bars();
    for (let i = this.at(x0); i < a.length && (i === 0 || a[i].t < x1); i++) {
      const c = a[i], s = 60 / c.bpm, len = 4 * c.n / c.d, u = 4 / c.d, ta = i === 0 ? x0 : Math.max(x0, c.t), tb = i + 1 < a.length ? Math.min(x1, a[i + 1].t) : x1;
      let st = len, m = 1; while (st * s * pps < 14) { st *= 2; m *= 2; }
      if (m === 1) { if (u * s * pps >= 14) st = u; if (st === u && u / 4 * s * pps > 16) st = u / 4; }
      for (let k = Math.ceil((c.b + (ta - c.t) / s - c.bar) / st - 1e-6); ; k++) {
        const b = k * st, t = c.t + (c.bar + b - c.b) * s; if (t >= tb - (i + 1 < a.length ? 1e-6 : 0)) break;
        const q = b / len, whole = Math.abs(q - Math.round(q)) < 1e-6, num = nb[i] + Math.round(q);
        if (whole && m > 1 && ((num - 1) % m + m) % m) { const off = ((num - 1) % m + m) % m, t2 = t - off * len * s; if (t2 >= ta) r.push([t2, 2, String(num - off)]); continue; }
        const bt = b / u; r.push([t, whole ? 2 : Math.abs(bt - Math.round(bt)) < 1e-6 ? 1 : 0, whole ? String(num) : '']);
      }
    }
    return r;
  }
};
var V = (() => {
  const cv = $('#cv'), ov = $('#ov'), g = cv.getContext('2d'), o = ov.getContext('2d');
  const V = { x0: 0, pps: 120, y0: 60, ppn: 22, dirty: true, want: 0, follow: true, mouseT: null };
  const COL = { sung: '#EFE6DA', ai: '#FF7A66', hand: '#B79CFF', doubt: '#FFC857' };
  const PIANO = 44, RUL = 20;
  let grid = [], W = 0, HH = 0, hover = null, drag = null, box = null, dpr = 1, oW = 0;
  const X = t => PIANO + (t - V.x0) * V.pps, TT = x => V.x0 + (x - PIANO) / V.pps;
  const Y = m => HH / 2 - (m - V.y0) * V.ppn, M = y => V.y0 + (HH / 2 - y) / V.ppn;
  const clips = () => [...S.clips.values()].filter(c => c.pitch);
  // ripresa a cui vale la scelta voce/accordi: quella selezionata, o quella al centro della vista
  V.current = () => { const s = selected(), l = clips(); if (s.length) return s[0].c; const t = TT((PIANO + W) / 2); return l.find(c => t >= c.start && t <= c.start + c.len) || l[0]; };
  const colour = n => n.f & fAuto && !n.k ? COL.doubt : n.k ? COL.hand : Math.abs(n.t - n.c) > 0.005 || n.dr !== 1 || n.vb !== 1 ? COL.ai : COL.sung;

  function size() {
    dpr = window.devicePixelRatio || 1; const r = cv.getBoundingClientRect(), q = ov.getBoundingClientRect();
    W = r.width; HH = r.height; oW = q.width;
    cv.width = Math.round(W * dpr); cv.height = Math.round(HH * dpr); ov.width = Math.round(oW * dpr); ov.height = Math.round(38 * dpr);
    V.dirty = true;
  }
  new ResizeObserver(size).observe(cv); size();

  const span = () => { const c = clips(); if (!c.length) return [0, 10]; return [Math.min(...c.map(x => x.start)), Math.max(...c.map(x => x.start + x.len))]; };
  V.fit = () => {
    const all = []; for (const c of clips()) for (const n of vis(c)) all.push([c.start + n.os, c.start + n.oe, n.t]);
    if (!all.length) return;
    const a = Math.min(...all.map(n => n[0])), b = Math.max(...all.map(n => n[1])), v = Math.min(b - a, 12);  // 12 secondi al massimo: le note restano leggibili
    V.pps = clamp((W - PIANO - 40) / Math.max(1, v + 0.6), 4, 900); V.x0 = a - 0.3;
    vfit(); V.dirty = true;
  };
  function vfit() {
    const t1 = TT(W), p = []; for (const c of clips()) for (const n of vis(c)) if (c.start + n.oe > V.x0 && c.start + n.os < t1) p.push(n.t);
    if (!p.length) return; p.sort((a, b) => a - b);
    const lo = p[Math.floor(p.length * 0.03)], hi = p[Math.ceil(p.length * 0.97) - 1]; V.y0 = (lo + hi) / 2; V.ppn = clamp((HH - 80) / Math.max(9, hi - lo + 4), 12, 46);
  }
  V.show = (t, m) => { if (t < TT(PIANO + 60) || t > TT(W - 100)) V.x0 = t - (W - PIANO) / V.pps / 2.5; if (Y(m) < 50 || Y(m) > HH - 50) V.y0 = m; V.follow = false; V.dirty = true; };
  V.listen = l => { if (!l.length) return; const c = l[0].c, ns = l.filter(q => q.c === c).map(q => q.n); send({ type: 'audition', clip: c.id, ...(c.poly ? { ids: ns.map(n => n.id) } : {}), s: Math.max(0, Math.min(...ns.map(n => n.os)) - 0.06), e: Math.max(...ns.map(n => n.oe)) + 0.06 }); };
  let lt = 0; V.listenSoon = l => { if (S.t.play) return; clearTimeout(lt); const ks = l.map(q => key(q.c.id, q.n.id)); const wait = k => { lt = setTimeout(() => { if (S.st.busy && k < 25) return wait(k + 1); V.listen(selected().filter(q => ks.includes(key(q.c.id, q.n.id)))); }, 90); }; wait(0); };

  // nastro: segue l'altezza in uscita, largo quanto il volume
  function ribbon(c, n, dm, col, alpha, shift) {
    const t = trk(c, n), k = (n.oe - n.os) / (n.e - n.s);
    if (!t) { const x = X(c.start + n.os + shift), w = (n.oe - n.os) * V.pps; g.globalAlpha = alpha * 0.5; g.fillStyle = col; rr(x, Y(n.t + dm) - 2, w, 4, 2); g.fill(); g.globalAlpha = 1; return; }
    const h = t.h, a = Math.max(t.o, Math.ceil(n.s / h)), b = Math.min(t.o + t.y.length - 1, Math.floor(n.e / h));
    const step = Math.max(1, Math.floor(1.2 / (V.pps * h * k))), up = [], dn = [];
    for (let i = a; i <= b; i += step) {
      const v = t.y[i - t.o]; if (v <= 0) continue;
      const x = X(c.start + n.os + shift + (i * h - n.s) * k), y = Y(v / 100 + dm), e = Math.min(1, (Math.min(i - a, b - i) + 1) * h / 0.025);
      const w = clamp((t.d[i - t.o] + (c.poly ? 62 : 52)) / 44, 0.07, 1) * Math.min(V.ppn * 0.42, 15) * (0.25 + 0.75 * e);
      up.push(x, y - w); dn.push(x, y + w);
    }
    if (up.length < 4) return;
    g.beginPath(); g.moveTo(up[0], up[1]); for (let i = 2; i < up.length; i += 2) g.lineTo(up[i], up[i + 1]); for (let i = dn.length - 2; i >= 0; i -= 2) g.lineTo(dn[i], dn[i + 1]); g.closePath();
    g.globalAlpha = alpha; g.fillStyle = col; g.fill(); g.globalAlpha = 1;
  }
  const rr = (x, y, w, h, r) => { g.beginPath(); if (g.roundRect) g.roundRect(x, y, w, h, r); else g.rect(x, y, w, h); };

  // ---------------------------------------------------------------- dal vivo: la voce scorre, in crema com'e' cantata, in lilla come esce
  const tr = []; let ly = 60, lg = 0;
  V.live = e => { tr.push([performance.now() / 1000, e.sung || 0, e.tuned || 0]); while (tr.length > 400) tr.shift(); V.dirty = true; };
  function drawLive() {
    g.setTransform(dpr, 0, 0, dpr, 0, 0); g.fillStyle = '#13111B'; g.fillRect(0, 0, W, HH);
    const now = performance.now() / 1000, tu = tune(), known = S.st.key.known !== false, ok = m => !known || inScale(m), last = tr.length ? tr[tr.length - 1] : [0, 0, 0], on = last[1] > 0 && now - last[0] < 0.3;
    if (on) { lg = now; ly += clamp(last[2] - ly, -14, 14) * (Math.abs(last[2] - ly) > 4 ? 0.12 : 0.02); }
    const pn = clamp(HH / 16, 18, 40), y0 = v => HH / 2 - (v - ly) * pn, right = W - 24, sx = 70;  // 70 px al secondo
    g.font = '600 11px "Avenir Next", "Segoe UI", sans-serif'; g.textBaseline = 'middle'; g.textAlign = 'right';
    for (let m = Math.floor(ly - HH / pn / 2) - 1; m <= ly + HH / pn / 2 + 1; m++) {
      const y = y0(m + tu), root = known && ((m - S.st.key.root) % 12 + 12) % 12 === 0; if (!ok(m)) continue;
      rr(PIANO, y - pn * 0.42, W - PIANO - 8, pn * 0.84, 6); g.fillStyle = root ? '#262038' : '#1B1827'; g.fill();
      g.fillStyle = root ? COL.ai : '#EFE6DA'; g.fillText(noteName(m), PIANO - 7, y);
    }
    for (const [q, c, w, a] of [[1, COL.sung, 1.5, 0.75], [2, COL.hand, Math.max(5, pn * 0.3), 1]]) {
      g.beginPath(); let pen = null;
      for (const p of tr) { const x = right - (now - p[0]) * sx; if (p[q] <= 0 || x < PIANO) { pen = null; continue; } const y = y0(p[q]); if (pen && p[0] - pen[0] < 0.2 && Math.abs(p[q] - pen[q]) < 5) g.lineTo(x, y); else { g.moveTo(x, y); g.lineTo(x + 0.1, y); } pen = p; }
      g.strokeStyle = c; g.lineWidth = w; g.globalAlpha = a; g.lineCap = g.lineJoin = 'round'; g.stroke(); g.globalAlpha = 1;
    }
    // la nota di adesso, grande
    const v = on ? last : null, cx = PIANO + 22; g.textAlign = 'left';
    g.fillStyle = 'rgba(19,17,27,.82)'; rr(cx - 10, 16, 196, 104, 12); g.fill();
    g.fillStyle = v ? '#EFE6DA' : '#564F6C'; g.font = '600 54px "Avenir Next", "Segoe UI", sans-serif'; g.fillText(v ? noteName(v[2] - tu) : '–', cx, 54);
    const d = v ? Math.round((v[2] - v[1]) * 100) : 0, mid = cx + 88, hw = 76;
    g.fillStyle = '#332E46'; rr(cx, 94, hw * 2 + 16, 5, 2.5); g.fill(); g.fillStyle = '#7D7594'; g.fillRect(mid - 4, 90, 1, 13);
    if (v) { const q = clamp(-d, -100, 100) / 100 * hw; g.fillStyle = COL.sung; rr(mid - 8 + q, 89, 9, 15, 4); g.fill(); g.font = '600 11px "Avenir Next", "Segoe UI", sans-serif'; g.textAlign = 'right'; g.fillStyle = '#A59DB8'; g.fillText((d > 0 ? '+' : '') + d + ' ct', cx + 172, 40); if (S.t.delay) g.fillText(S.t.delay.toFixed(1) + ' ms', cx + 172, 58); }
    else if (!lg) { g.textAlign = 'center'; g.fillStyle = '#A59DB8'; g.font = '15px "Avenir Next", "Segoe UI", sans-serif'; g.fillText(T('Sing: the DAW must be monitoring the input of this track.', 'Canta: nella DAW la traccia deve avere il monitor dell\'ingresso attivo.'), PIANO + (W - PIANO) / 2, HH / 2); }
    g.textAlign = 'left';
  }
  function draw() {
    if (S.p.live > 0.5) return drawLive();
    g.setTransform(dpr, 0, 0, dpr, 0, 0); g.fillStyle = '#13111B'; g.fillRect(0, 0, W, HH);
    const m0 = Math.floor(M(HH)) - 1, m1 = Math.ceil(M(0)) + 1, tu = tune();
    for (let m = m0; m <= m1; m++) {
      const y = Y(m + tu + 0.5), on = inScale(m), root = ((m - S.st.key.root) % 12 + 12) % 12 === 0;
      if (on) { g.fillStyle = root ? '#262038' : '#1B1827'; g.fillRect(PIANO, y, W, V.ppn); }
      g.fillStyle = '#0F0D16'; g.fillRect(PIANO, y, W, 1);
    }
    // griglia del tempo: battute della DAW se si conoscono, altrimenti secondi
    g.font = '10px "Avenir Next", "Segoe UI", sans-serif'; g.textBaseline = 'middle'; g.textAlign = 'left';
    const t1 = TT(W), lines = [];
    if (TM.a.length) grid = TM.lines(V.x0, t1, V.pps);
    else { grid = []; const bpm = S.t.bpm, beat = bpm > 0 ? 60 / bpm : 1, off = bpm > 0 ? S.t.beat0 || 0 : 0, big = bpm > 0 ? 4 : 5; let st = beat; while (st * V.pps < 14) st *= st === beat ? big : 2; const lab = Math.max(st, bpm > 0 ? beat * 4 : 1); for (let k = Math.ceil((V.x0 - off) / st); k * st + off <= t1; k++) { const t = k * st + off, q = k * st / lab, w = Math.abs(q - Math.round(q)) < 1e-6; grid.push([t, w ? 2 : 1, !w ? '' : bpm > 0 ? String(Math.round(k * st / beat / 4) + 1) : Math.floor(t / 60) + ':' + String(Math.floor(t % 60)).padStart(2, '0')]); } }
    for (const [t, w, l] of grid) { const x = X(t); g.fillStyle = w === 2 ? '#39334F' : w ? '#262137' : '#1E1A2B'; g.fillRect(x, RUL, 1, HH); if (l) lines.push([x, l]); }
    // note
    const tag = [];
    for (const c of clips()) {
      const cx = X(c.start), ce = X(c.start + c.len);
      g.fillStyle = 'rgba(183,156,255,.5)'; g.fillRect(cx, RUL, 1, HH); g.fillRect(ce, RUL, 1, HH);
      for (const n of vis(c)) {
        const A = c.start + n.os, B = c.start + n.oe; if (B < V.x0 || A > t1) continue;
        const ks = key(c.id, n.id), sel = S.sel.has(ks), dr = drag && drag.moved && sel ? drag : null, hv = hover && hover.k === ks;
        const tg = dr && dr.mode === 'pitch' ? dr.to(n) : n.t, sh = dr && dr.mode === 'time' ? dr.dt : 0, col = dr ? COL.hand : colour(n);
        const m = dr && dr.mode === 'edge' && dr.n.id === n.id ? Object.assign({}, n, dr.side < 0 ? { os: dr.at } : { oe: dr.at }) : n;
        const x = X(c.start + m.os + sh), w = X(c.start + m.oe + sh) - x, y = Y(tg), hr = Math.min(V.ppn * 0.5, 17);
        // binario dell'altezza d'arrivo
        rr(x, y - hr, w, hr * 2, 5); g.fillStyle = sel ? 'rgba(183,156,255,.20)' : hv ? 'rgba(239,230,218,.10)' : 'rgba(239,230,218,.045)'; g.fill();
        if (sel || hv) { g.strokeStyle = sel ? COL.hand : 'rgba(239,230,218,.35)'; g.lineWidth = 1; g.stroke(); }
        // altezza cantata, quando e' diversa
        const t = trk(c, n);
        if (t && !n.m && Math.abs(tg - n.c) > 0.03) { g.beginPath(); let pen = false; const k = (m.oe - m.os) / (n.e - n.s), s2 = Math.max(1, Math.floor(1.5 / (V.pps * t.h))); for (let i = Math.max(t.o, Math.ceil(n.s / t.h)); i <= n.e / t.h && i - t.o < t.p.length; i += s2) { const v = t.p[i - t.o]; if (v <= 0) { pen = false; continue; } const px = X(c.start + m.os + sh + (i * t.h - n.s) * k), py = Y(v / 100); if (pen) g.lineTo(px, py); else g.moveTo(px, py); pen = true; } g.strokeStyle = 'rgba(165,157,184,.55)'; g.lineWidth = 1; g.setLineDash([2, 3]); g.stroke(); g.setLineDash([]); }
        ribbon(c, m, tg - n.t, col, n.m ? 0.15 : S.p.active > 0.5 ? 0.95 : 0.35, sh);
        if (w > 30 && V.ppn > 15 && (sel || hv || w > 46)) tag.push([x + 5, y - hr - 7, noteName(tg - tu), sel || hv ? '#EFE6DA' : '#8E86A6']);
        if (n.f & fAuto && !n.k) tag.push([x + w / 2 - 3, y + hr + 9, '?', COL.doubt]);
        if (hv && !drag) { g.fillStyle = '#EFE6DA'; for (const q of [x + 2.5, x + w - 4.5]) { rr(q, y - hr * 0.55, 2, hr * 1.1, 1); g.fill(); } }
      }
    }
    for (const [x, y, s, c] of tag) { g.fillStyle = c; g.font = (s === '?' ? '700 13px' : '600 10px') + ' "Avenir Next", "Segoe UI", sans-serif'; g.fillText(s, x, y); }
    if (box) { g.fillStyle = 'rgba(183,156,255,.13)'; g.strokeStyle = COL.hand; const b = [Math.min(box.x, box.x2), Math.min(box.y, box.y2), Math.abs(box.x2 - box.x), Math.abs(box.y2 - box.y)]; g.fillRect(...b); g.strokeRect(...b); }
    if (drag && drag.moved && drag.label) { const s = drag.label(); g.font = '600 13px "Avenir Next", "Segoe UI", sans-serif'; const w = g.measureText(s).width + 16, x = clamp(drag.x - w / 2, PIANO, W - w), y = Math.max(RUL + 4, drag.y - 44); rr(x, y, w, 24, 7); g.fillStyle = COL.hand; g.fill(); g.fillStyle = '#1B1233'; g.fillText(s, x + 8, y + 12.5); }
    // righello, punto di lettura, tastiera
    g.fillStyle = '#1B1826'; g.fillRect(0, 0, W, RUL); g.font = '10px "Avenir Next", "Segoe UI", sans-serif';
    if (S.t.loop && TM.a.length) { const a = X(TM.time(S.t.loop[0])), b = X(TM.time(S.t.loop[1])); g.fillStyle = 'rgba(255,200,87,.28)'; g.fillRect(Math.max(PIANO, a), 0, b - Math.max(PIANO, a), 5); }
    let lx = -99; for (const [x, l] of lines) if (x - lx > 46) { lx = x; g.fillStyle = '#A59DB8'; g.fillText(l, x + 4, RUL / 2 + 1); }
    const cx = S.cur == null ? -1 : X(S.cur); if (cx >= PIANO) { g.fillStyle = COL.hand; g.fillRect(cx, RUL, 1.5, HH); g.beginPath(); g.moveTo(cx - 5, RUL - 9); g.lineTo(cx + 6.5, RUL - 9); g.lineTo(cx + .75, RUL + 1); g.closePath(); g.fill(); }  // cursore: dove si incolla
    const px = X(pos()); if (px >= PIANO) { g.fillStyle = '#EFE6DA'; g.fillRect(px, 0, 1.5, HH); }
    g.fillStyle = '#1B1826'; g.fillRect(0, 0, PIANO, RUL); g.fillStyle = S.t.play ? '#EFE6DA' : '#A59DB8'; g.textAlign = 'right'; g.font = '600 11px "Avenir Next", "Segoe UI", sans-serif'; g.fillText(TM.a.length ? TM.label(pos()) : pos().toFixed(1), PIANO - 7, RUL / 2 + 1); g.font = '10px "Avenir Next", "Segoe UI", sans-serif';
    g.fillStyle = '#1B1826'; g.fillRect(0, RUL, PIANO, HH); g.textAlign = 'right';
    for (let m = m0; m <= m1; m++) { const y = Y(m + tu), on = inScale(m); if (y < RUL + 6) continue; if (on || V.ppn > 24) { g.fillStyle = on ? (((m - S.st.key.root) % 12 + 12) % 12 === 0 ? COL.ai : '#EFE6DA') : '#564F6C'; g.fillText(noteName(m), PIANO - 7, y); } }
    g.textAlign = 'left'; g.fillStyle = '#332E46'; g.fillRect(PIANO, RUL, 1, HH);
    over(px);
  }
  function over() {
    o.setTransform(dpr, 0, 0, dpr, 0, 0); o.clearRect(0, 0, oW, 38);
    const [a, b] = span(), k = oW / Math.max(0.1, b - a); let lo = 200, hi = 0;
    for (const c of clips()) for (const n of vis(c)) { lo = Math.min(lo, n.t); hi = Math.max(hi, n.t); }
    for (const c of clips()) for (const n of vis(c)) { o.fillStyle = colour(n); o.globalAlpha = n.m ? .2 : .85; o.fillRect((c.start + n.os - a) * k, 33 - 28 * (n.t - lo) / Math.max(6, hi - lo), Math.max(1.5, (n.oe - n.os) * k - 0.5), 2.5); }
    o.globalAlpha = 1; if (!clips().length) return;
    const x = (V.x0 - a) * k, w = (W - PIANO) / V.pps * k; o.fillStyle = 'rgba(239,230,218,.09)'; o.fillRect(x, 0, w, 38); o.strokeStyle = 'rgba(239,230,218,.45)'; o.strokeRect(x + .5, .5, w - 1, 37);
    o.fillStyle = '#EFE6DA'; o.fillRect((pos() - a) * k, 0, 1, 38);
  }
  // Punto di lettura: scorre con l'orologio del computer e si corregge piano su quello che dice la DAW; i salti si seguono subito.
  let ck = 0, ckAt = 0;
  const pos = () => { if (!S.t.play) return S.t.pos; const n = performance.now() / 1000, dt = Math.min(0.1, Math.max(0, n - ckAt)), tgt = S.t.pos + Math.min(0.2, n - (S.tAt || 0) / 1000); ckAt = n; ck += dt; const d = tgt - ck; if (Math.abs(d) > 0.12) ck = tgt; else ck += d * Math.min(1, dt * 6); return ck; };
  V.clock = e => {
    const was = S.t; TM.learn(e);
    if (e.play && !was.play) { ck = e.pos; ckAt = performance.now() / 1000; S.cur = null; if (!S.noFollow) { V.follow = true; foll(); } }
    if (!e.play && (was.play || Math.abs(e.pos - was.pos) > 0.03)) {  // cursore della DAW spostato a trasporto fermo: la vista ci va
      S.cur = null; const x = X(e.pos);
      if (!S.noFollow && S.p.live < 0.5 && clips().length && !drag && !box && (x < PIANO + 4 || x > W - 16)) V.x0 = e.pos - (W - PIANO) / V.pps * 0.25;
      V.dirty = true;
    }
    if (was.play && !e.play && TM.dirty) { TM.dirty = false; send({ type: 'ui', data: { map: TM.a } }); }
  };
  let last = -1;
  const loop = () => {
    requestAnimationFrame(loop);
    const p = pos(), km = typing() ? 3 : document.querySelector('.ovl') ? 0 : S.p.live > 0.5 || !clips().length ? 2 : 1;
    if (km !== V.km) { V.km = km; if (H.keys) H.keys(km); }  // al plugin: quali tasti sono nostri e quali della DAW
    if (S.t.play && V.follow && !drag && (clips().length || S.p.live < 0.5)) {  // anche durante la prima cattura, a editor vuoto
      const x = X(p); if (x > W - 60 || x < PIANO) { V.x0 = p - 60 / V.pps; V.dirty = true; } }
    if (p !== last) { last = p; V.dirty = true; }
    const cu = V.current(), ci = cu ? cu.id + ':' + !!cu.poly : ''; if (ci !== V.ck) { V.ck = ci; modeUi(); inspKey = ''; insp(); }
    if (V.dirty) { V.dirty = false; draw(); }
  };
  requestAnimationFrame(loop);

  // ---------------------------------------------------------------- mouse: un solo puntatore, il gesto dipende da dove si prende
  function hit(x, y) {
    if (x < PIANO || y < RUL) return null;
    let best = null, bd = 1e9; const t = TT(x), hr = Math.max(9, Math.min(V.ppn * 0.5, 17)) + 3;
    for (const c of clips()) for (const n of vis(c)) {
      const a = X(c.start + n.os), b = X(c.start + n.oe); if (x < a - 3 || x > b + 3) continue;
      const q = trk(c, n), i = q ? clamp(Math.round((n.s + (t - c.start - n.os) * (n.e - n.s) / (n.oe - n.os)) / q.h) - q.o, 0, q.y.length - 1) : 0, v = q && q.y[i] > 0 ? q.y[i] / 100 : n.t;
      const d = Math.min(Math.abs(y - Y(n.t)), Math.abs(y - Y(v))); if (d > hr || d >= bd) continue;
      const ed = Math.min(8, (b - a) * 0.22); bd = d; best = { c, n, k: key(c.id, n.id), edge: x < a + ed ? -1 : x > b - ed ? 1 : 0 };
    }
    return best;
  }
  const at = e => { const r = cv.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top]; };
  cv.onpointermove = e => {
    if (S.p.live > 0.5) return;
    const [x, y] = at(e); V.mouseT = TT(x);
    if (drag) {
      if (!drag.moved && Math.hypot(x - drag.sx, y - drag.sy) < 3) return;
      drag.moved = true; drag.x = x; drag.y = y; drag.free = e.altKey;
      if (drag.mode === 'time') drag.dt = (x - drag.sx) / V.pps;
      if (drag.mode === 'edge') { const n = drag.n, v = TT(x) - drag.c.start; drag.at = drag.side < 0 ? clamp(v, 0, n.oe - 0.03) : clamp(v, n.os + 0.03, drag.c.len); }
    } else if (box) { box.x2 = x; box.y2 = y; pick(); }
    else { const h = hit(x, y); if ((h && h.k + h.edge) !== (hover && hover.k + hover.edge)) hover = h; cv.style.cursor = !h ? 'crosshair' : h.edge ? 'ew-resize' : e.shiftKey ? 'move' : 'ns-resize'; }
    V.dirty = true;
  };
  function pick() { const a = TT(Math.min(box.x, box.x2)), b = TT(Math.max(box.x, box.x2)), hi = M(Math.min(box.y, box.y2)), lo = M(Math.max(box.y, box.y2)); S.sel = new Set(box.keep); for (const c of clips()) for (const n of vis(c)) if (c.start + n.oe > a && c.start + n.os < b && n.t > lo - 0.4 && n.t < hi + 0.4) S.sel.add(key(c.id, n.id)); }
  cv.onpointerdown = e => {
    if (e.button || S.p.live > 0.5) return; const [x, y] = at(e); if (document.activeElement) document.activeElement.blur(); cv.setPointerCapture(e.pointerId);
    const h = hit(x, y);
    if (!h) { box = { x, y, x2: x, y2: y, keep: e.shiftKey || e.metaKey || e.ctrlKey ? [...S.sel] : [] }; if (!box.keep.length) S.sel.clear(); side(); insp(); V.dirty = true; return; }
    if (e.metaKey || e.ctrlKey) { if (S.sel.has(h.k)) S.sel.delete(h.k); else S.sel.add(h.k); side(); insp(); V.dirty = true; return; }
    if (!S.sel.has(h.k)) S.sel = new Set([h.k]);
    const base = { sx: x, sy: y, x, y, c: h.c, n: h.n, moved: false };
    if (h.edge) drag = Object.assign(base, { mode: 'edge', side: h.edge, at: h.edge < 0 ? h.n.os : h.n.oe, label() { const d = Math.round(1000 * (this.at - (this.side < 0 ? this.n.os : this.n.oe))); return (d > 0 ? '+' : '') + d + ' ms'; } });
    else if (e.shiftKey) drag = Object.assign(base, { mode: 'time', dt: 0, label() { const d = Math.round(1000 * this.dt); return (d > 0 ? '+' : '') + d + ' ms'; } });
    else drag = Object.assign(base, {
      mode: 'pitch', ref: M(y) - h.n.t,
      // la nota presa va sul grado della scala piu' vicino; le altre selezionate si muovono dello stesso intervallo
      main() { const v = M(this.y) - this.ref; return this.free ? v : nearestInScale(v); },
      to(n) { return n.t + this.main() - this.n.t; },
      label() { const v = this.main(), q = v - tune(), c = Math.round((q - Math.round(q)) * 100); return noteName(q) + (c ? ' ' + (c > 0 ? '+' : '') + c : ''); }
    });
    side(); insp(); V.dirty = true;
  };
  cv.onpointerup = () => {
    if (box) { if (Math.hypot(box.x2 - box.x, box.y2 - box.y) < 3 && box.x > PIANO) V.cursor(snap(TT(box.x))); box = null; side(); insp(); V.dirty = true; return; }
    const d = drag; drag = null; V.dirty = true; if (!d) return; const l = selected();
    if (!d.moved) { if (!S.t.play) V.listen([{ c: d.c, n: d.n }]); return; }
    if (d.mode === 'pitch') { const dm = d.main() - d.n.t; for (const q of l) q.n.t += 0; edit(l, n => ({ t: n.t + dm })); }
    else if (d.mode === 'time') edit(d.dt > 0 ? l.slice().reverse() : l, n => ({ os: n.os + d.dt, oe: n.oe + d.dt }));
    else edit([{ c: d.c, n: d.n }], () => d.side < 0 ? { os: d.at } : { oe: d.at });
    V.listenSoon(l);
  };
  const snap = t => { let b = t, d = 7 / V.pps; for (const [q] of grid) if (Math.abs(q - t) < d) { d = Math.abs(q - t); b = q; } return b; };
  V.cursor = t => { S.cur = t; V.dirty = true; };
  cv.onpointercancel = () => { drag = box = null; V.dirty = true; };
  cv.onpointerleave = () => { hover = null; V.mouseT = null; V.dirty = true; };
  cv.ondblclick = e => {
    const [x, y] = at(e), h = hit(x, y); if (h) return edit([h], n => ({ t: nearestInScale(n.t) }));
    const t = TT(x), c = clips().find(q => q.poly && t > q.start && t < q.start + q.len);  // accordi: nota sfuggita al riconoscimento
    if (c && x > PIANO && y > RUL && S.p.live < 0.5) send({ type: 'add', clip: c.id, at: t - c.start, m: M(y) });
  };
  const zoom = (f, x) => { const t = TT(x); V.pps = clamp(V.pps * f, 4, 900); V.x0 = t - (x - PIANO) / V.pps; V.dirty = true; };
  cv.addEventListener('wheel', e => {
    e.preventDefault(); const [x, y] = at(e);
    if (e.metaKey || e.ctrlKey) { if (e.altKey) { const m = M(y); V.ppn = clamp(V.ppn * Math.exp(-e.deltaY * 0.004), 8, 70); V.y0 = m - (HH / 2 - y) / V.ppn; } else zoom(Math.exp(-e.deltaY * 0.004), x); }
    else { const dx = e.shiftKey && !e.deltaX ? e.deltaY : e.deltaX; V.x0 += dx / V.pps; if (!e.shiftKey) V.y0 -= e.deltaY / V.ppn; if (dx) V.follow = false;
      const c = clips(); if (c.length) {  // non ci si perde: resta sempre in vista qualcosa della ripresa
        const [a, b] = span(), w = (W - PIANO) / V.pps, h = HH / 2 / V.ppn, ms = c.flatMap(q => vis(q).map(n => n.t)); V.x0 = clamp(V.x0, Math.min(a, pos()) - w * 0.8, Math.max(b, pos()) - w * 0.2);
        if (ms.length) V.y0 = clamp(V.y0, Math.min(...ms) - h + 2, Math.max(...ms) + h - 2);
      }
    }
    foll(); V.dirty = true;
  }, { passive: false });
  const foll = () => $('#follow').classList.toggle('on', V.follow);
  $('#zi').onclick = () => zoom(1.4, W / 2); $('#zo').onclick = () => zoom(1 / 1.4, W / 2); $('#fit').onclick = V.fit; $('#follow').onclick = () => { V.follow = !V.follow; S.noFollow = !V.follow; foll(); }; foll();
  const jump = e => { const r = ov.getBoundingClientRect(), [a, b] = span(); V.x0 = a + (e.clientX - r.left) / r.width * (b - a) - (W - PIANO) / V.pps / 2; V.follow = false; foll(); V.dirty = true; };
  ov.onpointerdown = e => { ov.setPointerCapture(e.pointerId); jump(e); }; ov.onpointermove = e => { if (e.buttons) jump(e); };
  // ---------------------------------------------------------------- tastiera
  const typing = () => { const a = document.activeElement; return !!a && /^(INPUT|SELECT|TEXTAREA)$/.test(a.tagName) && a.type !== 'range'; };
  const upBeats = d => { if (!TM.a.length) return d; const t = S.cur == null ? pos() : S.cur, b = 60 / TM.a[TM.at(t)].bpm; return Math.max(1, Math.ceil(d / b - 0.06)) * b; };  // durata portata al battito intero
  const mmss = c => TM.a.length ? T('bars ', 'battute ') + TM.label(c.start) + ' – ' + TM.label(c.start + c.len) : Math.round(c.start) + ' – ' + Math.round(c.start + c.len) + ' s';
  function copy() {
    const l = selected(); if (!l.length) return 0; const c = l[0].c, ns = l.filter(q => q.c === c).map(({ n }) => { const { y, yo, ...o } = n; return o; });
    V.board = { clip: c.id, ns, a: c.start + Math.min(...ns.map(n => n.os)), b: c.start + Math.max(...ns.map(n => n.oe)) }; return ns.length;
  }
  function paste(t) {
    const b = V.board; if (!b) return say(T('Nothing copied yet.', 'Non hai ancora copiato niente.'), 3000);
    const c = S.clips.get(b.clip); if (!c) return say(T('The take these notes came from is gone.', 'La ripresa da cui vengono queste note non c\'è più.'), 4000);
    if (t < c.start - 1e-6 || t > c.start + c.len - 0.05) return say(T('Notes paste inside their own take: put the cursor in ', 'Le note si incollano dentro la loro ripresa: metti il cursore fra ') + mmss(c), 6000);
    send({ type: 'paste', clip: c.id, at: Math.max(0, t - c.start), notes: b.ns }); V.cursor(t + upBeats(b.b - b.a));
    if (X(t) < PIANO || X(t) > W - 40) V.x0 = t - (W - PIANO) / V.pps * 0.25;
  }
  function step(d, ext) {  // nota prima o dopo, nel tempo
    const all = []; for (const c of clips()) for (const n of vis(c)) all.push({ c, n, t: c.start + n.os }); if (!all.length) return; all.sort((a, b) => a.t - b.t || a.n.t - b.n.t);
    const ix = all.map((q, i) => S.sel.has(key(q.c.id, q.n.id)) ? i : -1).filter(i => i >= 0), from = S.cur == null ? pos() : S.cur;
    let i = ix.length ? (d > 0 ? ix[ix.length - 1] : ix[0]) + d : d > 0 ? all.findIndex(q => q.t >= from) : all.length - 1 - [...all].reverse().findIndex(q => q.t <= from); i = clamp(i, 0, all.length - 1);
    const q = all[i], k = key(q.c.id, q.n.id); if (ext) S.sel.add(k); else S.sel = new Set([k]);
    const x = X(q.t), y = Y(q.n.t); if (x < PIANO + 10 || x > W - 60) V.x0 = q.t - (W - PIANO) / V.pps * 0.3; if (y < RUL + 20 || y > HH - 20) V.y0 = q.n.t; side(); insp(); if (!ext) V.listenSoon([q]);
  }
  let audEnd = 0;
  const hush = () => { if (performance.now() < audEnd) { audEnd = 0; const c = clips()[0]; if (c) send({ type: 'audition', clip: c.id, s: 0, e: 0 }); return true; } return false; };
  function listenKey() {
    if (S.t.play || hush()) return; const l = selected();
    if (l.length) { V.listen(l); const n = l.map(q => q.n); audEnd = performance.now() + 1000 * (Math.max(...n.map(x => x.oe)) - Math.min(...n.map(x => x.os)) + 0.3); return; }
    const t = S.cur == null ? pos() : S.cur, c = clips().find(q => t >= q.start && t < q.start + q.len); if (!c) return;
    const s = t - c.start, e = Math.min(c.len, s + 12); send({ type: 'audition', clip: c.id, s, e }); audEnd = performance.now() + 1000 * (e - s);
  }
  const redraw = () => { side(); insp(); V.dirty = true; };
  // una scorciatoia; dice se era nostra. Nel plugin la chiama la finestra nativa, nel browser e su Windows la pagina
  function onKey(e) {
    const k = e.key.toLowerCase(), l = selected(), some = l.length > 0;
    if (e.meta) {
      if (k === 'z') send({ type: e.shift ? 'redo' : 'undo' }); else if (k === 'y') send({ type: 'redo' });
      else if (k === 'a') { S.sel = new Set(); if (!e.shift) for (const c of clips()) for (const n of vis(c)) S.sel.add(key(c.id, n.id)); redraw(); }
      else if (k === 'c' || k === 'x') { const n = copy(); if (n) say(n === 1 ? T('1 note copied', '1 nota copiata') : n + T(' notes copied', ' note copiate'), 2500); else say(T('Select some notes first.', 'Prima seleziona qualche nota.'), 3000); if (n && k === 'x') act('del'); }
      else if (k === 'v') paste(S.cur == null ? pos() : S.cur);
      else if (k === 'd') { if (copy()) paste(V.board.a + upBeats(V.board.b - V.board.a)); }
      else if (k === '+' || k === '=') zoom(1.4, W / 2); else if (k === '-') zoom(1 / 1.4, W / 2); else if (k === '0') V.fit();
      else if ((k === 'arrowup' || k === 'arrowdown') && some) { const d = k === 'arrowup' ? 12 : -12; edit(l, n => ({ t: n.t + d })); V.listenSoon(l); }
      else return false;
    }
    else if (k === 'arrowup' || k === 'arrowdown') { if (!some) { V.y0 += k === 'arrowup' ? 2 : -2; V.dirty = true; return true; } const d = (k === 'arrowup' ? 1 : -1) * (e.shift ? 0.1 : 1); edit(l, n => ({ t: n.t + d })); V.listenSoon(l); }
    else if (k === 'arrowleft' || k === 'arrowright') {
      const d = k === 'arrowright' ? 1 : -1; if (!e.alt) step(d, e.shift);
      else if (some) { const m = d * (e.shift && TM.a.length ? 15 / TM.a[TM.at(l[0].c.start + l[0].n.os)].bpm : 0.01); edit(m > 0 ? l.slice().reverse() : l, n => ({ os: n.os + m, oe: n.oe + m })); }
    }
    else if (e.alt) return false;
    else if (k === 's') act('split'); else if (k === 'j') act('merge'); else if (k === 'm') act('mute'); else if (k === 'q') act('snap'); else if (k === 'r') act('reset');
    else if (k === 'delete' || k === 'backspace') act('del');
    else if (k === 'n') check(e.shift ? -1 : 1);
    else if (k === 'b') { S.p.active = S.p.active > 0.5 ? 0 : 1; send({ type: 'set', id: 'active', value: S.p.active }); head(); }
    else if (k === 'f') $('#follow').onclick();
    else if (k === 'z') { if (!some) V.fit(); else { const a = Math.min(...l.map(q => q.c.start + q.n.os)), b = Math.max(...l.map(q => q.c.start + q.n.oe)); V.pps = clamp((W - PIANO) / (b - a) / 1.25, 4, 900); V.x0 = a - (b - a) * 0.12; V.y0 = (Math.min(...l.map(q => q.n.t)) + Math.max(...l.map(q => q.n.t))) / 2; } }
    else if (k === 'enter') listenKey(); else if (k === 'escape') { hush(); S.sel.clear(); S.cur = null; redraw(); }
    else if (k === 'home' || k === 'end') { const [a, b] = span(); V.x0 = k === 'home' ? a - 0.3 : b - (W - PIANO - 30) / V.pps; }
    else return false;
    V.dirty = true; return true;
  }
  window.__key = onKey;
  addEventListener('keydown', e => {
    if (typing() || document.querySelector('.ovl') || S.p.live > 0.5 || !clips().length) return;
    if (onKey({ key: e.key, meta: e.metaKey || e.ctrlKey, shift: e.shiftKey, alt: e.altKey })) { e.preventDefault(); e.stopPropagation(); }
  });
  // ---------------------------------------------------------------- file audio trascinati nella finestra
  const st = $('#stage');
  st.ondragover = e => { e.preventDefault(); $('#drop').style.display = 'flex'; }; st.ondragleave = () => { $('#drop').style.display = 'none'; };
  st.ondrop = async e => {
    e.preventDefault(); $('#drop').style.display = 'none'; const f = e.dataTransfer.files[0]; if (!f) return;
    try {
      const b = await new OfflineAudioContext(1, 1, 48000).decodeAudioData(await f.arrayBuffer()), ch = Math.min(2, b.numberOfChannels), D = [...Array(ch)].map((_, i) => b.getChannelData(i)), N = b.length, Q = 60000;
      S.justCaptured = true;
      for (let i = 0; i < N; i += Q) {
        const m = Math.min(Q, N - i), x = new Float32Array(m * ch); for (let j = 0; j < m; j++) for (let c = 0; c < ch; c++) x[j * ch + c] = D[c][i + j];
        const u = new Uint8Array(x.buffer); let s = ''; for (let j = 0; j < u.length; j += 8192) s += String.fromCharCode.apply(null, u.subarray(j, j + 8192));
        await send(Object.assign({ type: 'import', data: btoa(s), end: i + m >= N }, i ? {} : { begin: true, channels: ch, sr: b.sampleRate, at: S.t.pos || 0 }));
      }
    } catch (x) { S.msg = T('This file cannot be read as audio.', 'Questo file non si legge come audio.'); S.msgT = Date.now() + 6000; status(); }
  };
  return V;
})();
(async () => { IT = (await store('lang')) === 'it'; all(); connect(); })();
