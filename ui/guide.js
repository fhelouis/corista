// FCP - guida a riquadri della prima apertura, uguale per tutti i software (copia di VIXER/FCP_ECOSYSTEM/fcp-guide/guide.js:
// non modificarla nel singolo software, rilancia VIXER/FCP_ECOSYSTEM/fcp-guide/copia.sh).
// Velo scuro con il buco sopra la zona disegnato in SVG: un'ombra da 9999px su Windows (WebView2) diventava tutta nera.
// Esce una volta sola: conta come vista appena si apre (le altre istanze del plugin non la mostrano), poi si riapre col ?.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
//
// FCPGuide.init({
//   name: 'DESY',                       nome del software nel benvenuto
//   accent: '#d9a441',                  colore del riquadro e dei pulsanti (colore del prodotto)
//   lang: () => 'it' | 'en',
//   steps: [{ sel: '#main', t: ['Title', 'Titolo'], x: ['Text', 'Testo'], before: () => {} }, ...]  (senza sel: al centro;
//          sel puo' essere anche un elenco di selettori: il riquadro li racchiude tutti)
//   load: async () => '1' se gia' vista, save: v => {},   (nel plugin il file guide.json del software)
//   busy: () => true se c'e' un'altra finestra davanti (email, sostegno...): la guida aspetta
//   delay: 1200
// })
// FCPGuide.open() la riapre dal primo passo (pulsante ?).
(() => {
  const NS = 'http://www.w3.org/2000/svg';
  let O = null, ov = null;
  const L = (v) => Array.isArray(v) ? (O && O.lang && O.lang() === 'it' ? v[1] || v[0] : v[0]) : String(v || '');
  function css() {
    if (document.getElementById('fcpguide-css')) return;
    const s = document.createElement('style'); s.id = 'fcpguide-css';
    s.textContent = `
.fcpg{position:fixed;inset:0;z-index:9000;user-select:none;-webkit-user-select:none;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Helvetica,Arial,sans-serif}
.fcpg-veil{position:fixed;inset:0;width:100%;height:100%;pointer-events:none}.fcpg-veil path{fill:rgba(8,9,11,.66);fill-rule:evenodd}
.fcpg-hole{position:fixed;border-radius:10px;border:2px solid var(--fcpg-a);pointer-events:none;box-sizing:border-box}
.fcpg-card{position:fixed;box-sizing:border-box;width:380px;max-width:calc(100vw - 24px);background:#1d1f23;color:#e9e6df;border:1px solid rgba(255,255,255,.14);border-radius:12px;padding:16px 18px 14px;box-shadow:0 18px 50px rgba(0,0,0,.55);text-align:left}
.fcpg-step{font-weight:700;font-size:9px;line-height:1.2;letter-spacing:.2em;color:var(--fcpg-a)}
.fcpg-card h2{margin:4px 0 6px;font-size:16px;font-weight:700;color:#fff;letter-spacing:0;text-transform:none}
.fcpg-card p{margin:0 0 12px;color:#b9b5ac;line-height:1.55;font-size:12.5px;user-select:text;-webkit-user-select:text}
.fcpg-nav{display:flex;justify-content:space-between;gap:10px}
.fcpg-nav button{font-family:inherit;font-weight:600;font-size:12px;border-radius:8px;padding:7px 14px;cursor:pointer;border:1px solid rgba(255,255,255,.18);background:transparent;color:#d8d4cc}
.fcpg-nav button.go{background:var(--fcpg-a);border-color:var(--fcpg-a);color:#15110a}
.fcpg-nav button:focus-visible{outline:2px solid #fff;outline-offset:2px}`;
    document.head.append(s);
  }
  // riquadro della zona: un selettore, una funzione, o un elenco di selettori (il riquadro li racchiude tutti)
  function rectOf(sel) {
    if (!sel) return null;
    const list = Array.isArray(sel) ? sel : [sel];
    let L = 1e9, T = 1e9, R = -1e9, B = -1e9;
    for (const q of list) {
      const e = typeof q === 'function' ? q() : document.querySelector(q);
      if (!e) continue;
      const r = e.getBoundingClientRect();
      if (r.width <= 0 || r.height <= 0) continue;
      L = Math.min(L, r.left); T = Math.min(T, r.top); R = Math.max(R, r.right); B = Math.max(B, r.bottom);
    }
    return R > L ? { left: L, top: T, right: R, bottom: B, width: R - L, height: B - T } : null;
  }
  // zona fuori dalla finestra (pagina che scorre): la porta in vista prima di misurarla
  function reveal(sel) {
    const q = Array.isArray(sel) ? sel[0] : sel;
    const e = q && (typeof q === 'function' ? q() : document.querySelector(q));
    if (!e || !e.scrollIntoView) return;
    const r = e.getBoundingClientRect();
    if (r.top < 0 || r.bottom > innerHeight || r.left < 0 || r.right > innerWidth) {
      try { e.scrollIntoView({ block: r.height > innerHeight * 0.7 ? 'start' : 'center', inline: 'nearest', behavior: 'instant' }); } catch (x) { e.scrollIntoView(); }
    }
  }
  function close() { if (ov) { ov.remove(); ov = null; removeEventListener('resize', onResize); } }
  let onResize = () => {};
  function open(start) {
    if (!O) return;
    css(); close();
    // i passi con una zona che ora non si vede (nascosta in questa modalita') si saltano
    const steps = O.steps.filter(st => st && (!st.sel || st.before || rectOf(st.sel)));
    if (!steps.length) return;
    let i = Math.max(0, Math.min(steps.length - 1, start || 0));
    ov = document.createElement('div'); ov.className = 'fcpg'; ov.setAttribute('data-noi18n', ''); ov.style.setProperty('--fcpg-a', O.accent || '#d9a441');  // data-noi18n: testi gia' nella lingua giusta, i traduttori automatici (Factory) la saltano
    const veil = document.createElementNS(NS, 'svg'), vp = document.createElementNS(NS, 'path');
    veil.setAttribute('class', 'fcpg-veil'); veil.append(vp);
    const hole = document.createElement('div'); hole.className = 'fcpg-hole';
    const card = document.createElement('div'); card.className = 'fcpg-card';
    ov.append(veil, hole, card); document.body.append(ov);
    const veilAt = (x, y, w, h) => {
      const W = innerWidth, H = innerHeight;
      veil.setAttribute('viewBox', `0 0 ${W} ${H}`);
      if (w == null) { vp.setAttribute('d', `M0 0H${W}V${H}H0Z`); return; }
      const k = Math.max(0, Math.min(10, w / 2, h / 2));
      vp.setAttribute('d', `M0 0H${W}V${H}H0Z M${x + k} ${y}H${x + w - k}A${k} ${k} 0 0 1 ${x + w} ${y + k}V${y + h - k}A${k} ${k} 0 0 1 ${x + w - k} ${y + h}`
        + `H${x + k}A${k} ${k} 0 0 1 ${x} ${y + h - k}V${y + k}A${k} ${k} 0 0 1 ${x + k} ${y}Z`);
    };
    const it = O.lang && O.lang() === 'it';
    const show = () => {
      const st = steps[i];
      try { if (st.before) st.before(); } catch (e) {}
      card.innerHTML = '';
      const n = document.createElement('div'); n.className = 'fcpg-step'; n.textContent = `${i + 1} / ${steps.length}`;
      const h = document.createElement('h2'); h.textContent = L(st.t);
      const p = document.createElement('p'); p.textContent = L(st.x);
      const nav = document.createElement('div'); nav.className = 'fcpg-nav';
      const back = document.createElement('button'); back.textContent = i === 0 ? (it ? 'Salta la guida' : 'Skip guide') : (it ? 'Indietro' : 'Back');
      back.onclick = () => { if (i === 0) close(); else { i--; show(); } };
      const next = document.createElement('button'); next.className = 'go';
      next.textContent = i === steps.length - 1 ? (it ? 'Fine' : 'Done') : (it ? 'Avanti' : 'Next');
      next.onclick = () => { if (i === steps.length - 1) close(); else { i++; show(); } };
      nav.append(back, next); card.append(n, h, p, nav);
      reveal(st.sel);
      const r = rectOf(st.sel);
      const W = innerWidth, H = innerHeight, cw = Math.min(380, W - 24), ch = card.offsetHeight || 170;
      if (r && r.width > 0 && r.height > 0) {
        const pad = 6;
        const hx = Math.max(2, r.left - pad), hy = Math.max(2, r.top - pad);
        const hw = Math.min(W - 2, r.right + pad) - hx, hh = Math.min(H - 2, r.bottom + pad) - hy;
        Object.assign(hole.style, { display: 'block', left: hx + 'px', top: hy + 'px', width: hw + 'px', height: hh + 'px' });
        veilAt(hx, hy, hw, hh);
        let x = Math.min(W - cw - 12, Math.max(12, hx)), y = hy + hh + 12;
        if (y + ch > H - 10) y = hy - ch - 12;
        if (y < 10) {  // zona alta quanto la finestra: la scheda va di lato, o in basso sopra la zona
          y = Math.max(10, Math.min(H - ch - 10, hy + 20));
          if (hx > cw + 30) x = hx - cw - 14; else if (W - (hx + hw) > cw + 30) x = hx + hw + 14; else y = H - ch - 10;
        }
        x = Math.max(12, Math.min(W - cw - 12, x)); y = Math.max(10, Math.min(H - ch - 10, y));  // sempre dentro la finestra
        Object.assign(card.style, { left: x + 'px', top: y + 'px', transform: 'none' });
      } else {
        hole.style.display = 'none'; veilAt();
        Object.assign(card.style, { left: '50%', top: '50%', transform: 'translate(-50%,-50%)' });
      }
      next.focus();
    };
    onResize = () => { if (ov) show(); };
    addEventListener('resize', onResize);
    ov.addEventListener('keydown', e => {
      if (e.key === 'Escape') close();
      else if (e.key === 'ArrowRight' && i < steps.length - 1) { i++; show(); }
      else if (e.key === 'ArrowLeft' && i > 0) { i--; show(); }
      e.stopPropagation();
    });
    show();
  }
  async function init(o) {
    O = o;
    let done = false;
    try { done = String(await (O.load ? O.load() : null) || '') === '1'; } catch (e) {}
    if (done || window.__noGuide) return;
    setTimeout(function wait() {
      if (window.__noGuide) return;
      try { if (O.busy && O.busy()) { setTimeout(wait, 700); return; } } catch (e) {}
      try { if (O.save) O.save('1'); } catch (e) {}  // vista appena compare: non torna nelle altre istanze
      open(0);
    }, O.delay == null ? 1200 : O.delay);
  }
  window.FCPGuide = { init, open: () => open(0), close, isOpen: () => !!ov };
})();
