// FCP CORISTA - email obbligatoria, finestra About (licenza e donazione) e finestra di sostegno.
// Stesso modello dell'ecosistema FCP (PRECISION extras.js / email.js): software libero AGPL-3.0, donazione suggerita
// a MID SIDE APS (CORISTA 20 €, tutti i software FCP 30 €); chi ha donato non vede piu' la finestra di sostegno.
// Senza un'email valida CORISTA non si usa (nel plugin: audio in bypass). Funzioni del ponte (WebEditor del plugin):
//   H.account() -> {email, valid}   H.setAccount(email, lang) -> {ok, offline}   H.licensePost(obj) -> testo JSON
//   H.openUrl(url)   H.info() -> {version}   H.nagState() -> gia' vista in questa sessione della DAW   H.nagDone()
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
'use strict';
const LIC_URL = 'https://script.google.com/macros/s/AKfycbzcNs9qtD67_cmCjNOPdhsZIZLbBZHByu_RTJFM9QLEScBsRMWdf1kpXIr1FefgTRA/exec';
const SITE_URL = 'https://felicianochiriaco.it/software-corista.html';
const PRICE = 20, PRICE_ALL = 30, NAG_S = 8;
// impronta SHA-256 dell'email dell'autore (la stessa di PRECISION): l'autore e' sempre licenziato
const OWNER_H = 'b4addd78e48686c38d096d9bbe0eb2fe59643d9ff2ea73c2535a062d78a8405c';
const EMAIL_RE = /^[^\s@]+@[^\s@]+\.[^\s@]+$/;
let LIC = null, ACCOUNT = { email: '', valid: false }, VERSION = '1.1.0';

// nel browser (prova senza plugin): stesse funzioni con localStorage
const B = {
  account: async () => H.account ? H.account() : { email: localStorage.getItem('corista.email') || '', valid: !!localStorage.getItem('corista.email') },
  setAccount: async (e, l) => H.setAccount ? H.setAccount(e, l) : (localStorage.setItem('corista.email', e), { ok: true, offline: true }),
  licensePost: async o => H.licensePost ? H.licensePost(o) : null,
  openUrl: u => H.openUrl ? H.openUrl(u) : window.open(u, '_blank'),
  info: async () => H.info ? H.info() : { version: VERSION },
  nagState: async () => H.nagState ? H.nagState() : !!sessionStorage.getItem('corista.nag'),
  nagDone: () => H.nagDone ? H.nagDone() : sessionStorage.setItem('corista.nag', '1'),
};

function sha256(str) {
  const K = [0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2];
  const b = Array.from(new TextEncoder().encode(str)), l = b.length * 8;
  b.push(0x80); while (b.length % 64 !== 56) b.push(0);
  for (let i = 7; i >= 0; i--) b.push(i >= 4 ? 0 : (l >>> (i * 8)) & 255);
  let H = [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19];
  const r = (x, n) => (x >>> n) | (x << (32 - n)), W = new Array(64);
  for (let o = 0; o < b.length; o += 64) {
    for (let i = 0; i < 16; i++) W[i] = (b[o + 4 * i] << 24) | (b[o + 4 * i + 1] << 16) | (b[o + 4 * i + 2] << 8) | b[o + 4 * i + 3];
    for (let i = 16; i < 64; i++) { const s0 = r(W[i - 15], 7) ^ r(W[i - 15], 18) ^ (W[i - 15] >>> 3), s1 = r(W[i - 2], 17) ^ r(W[i - 2], 19) ^ (W[i - 2] >>> 10); W[i] = (W[i - 16] + s0 + W[i - 7] + s1) | 0; }
    let [a, bb, c, d, e, f, g, h] = H;
    for (let i = 0; i < 64; i++) {
      const t1 = (h + (r(e, 6) ^ r(e, 11) ^ r(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + W[i]) | 0, t2 = ((r(a, 2) ^ r(a, 13) ^ r(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c))) | 0;
      h = g; g = f; f = e; e = (d + t1) | 0; d = c; c = bb; bb = a; a = (t1 + t2) | 0;
    }
    H = H.map((v, i) => (v + [a, bb, c, d, e, f, g, h][i]) | 0);
  }
  return H.map(v => (v >>> 0).toString(16).padStart(8, '0')).join('');
}
const isOwner = e => sha256(String(e || '').trim().toLowerCase()) === OWNER_H;
const saveLic = () => { if (LIC) storeSet('license', JSON.stringify(LIC)); };

function overlay(cls) {
  const d = el('div', 'ovl ' + cls);
  document.body.append(d);
  d.addEventListener('keydown', e => e.stopPropagation());
  return d;
}

// ---------------------------------------------------------------- email obbligatoria
async function loadAccount() { try { ACCOUNT = Object.assign({ email: '', valid: false }, await B.account()); } catch (e) {} return ACCOUNT; }
function showEmailGate({ cancelable = false, message = '' } = {}) {
  document.querySelector('.ovl.email')?.remove();
  return new Promise(done => {
    const d = overlay('email'), c = el('div', 'ncard');
    c.innerHTML = `<img class="nlogo" src="symbol.svg" alt=""><h2>${cancelable ? T('Change email', 'Cambia email') : T('Enter your email to use CORISTA', 'Inserisci la tua email per usare CORISTA')}</h2>
      <p>${T('CORISTA is free. To use it, enter your email address: you only need to do it once.', 'CORISTA è gratuito. Per usarlo inserisci il tuo indirizzo email: basta farlo una volta.')}</p>
      <div class="lrow"><input type="email" class="lem" autocomplete="email" placeholder="${T('Your email', 'La tua email')}" value="${esc(ACCOUNT.email || (LIC && LIC.email) || '')}">
        <button class="go">${T('Continue', 'Continua')}</button>${cancelable ? `<button class="ghost no">${T('Cancel', 'Annulla')}</button>` : ''}</div>
      <div class="lmsg${message ? ' bad' : ''}">${esc(message)}</div>
      <p class="dim">${T('Your email is registered by Feliciano Chiriaco Plugins and added to the FCP mailing list for updates; unsubscribe anytime with the link in every email.',
        'La tua email viene registrata da Feliciano Chiriaco Plugins e aggiunta alla mailing list FCP per gli aggiornamenti; puoi disiscriverti quando vuoi con il link presente in ogni email.')}</p>`;
    d.append(c);
    const inp = c.querySelector('.lem'), go = c.querySelector('.go'), msg = c.querySelector('.lmsg');
    const close = ok => { d.remove(); done(ok); };
    if (cancelable) c.querySelector('.no').onclick = () => close(false);
    go.onclick = async () => {
      const email = String(inp.value || '').trim().toLowerCase();
      if (!EMAIL_RE.test(email)) { msg.className = 'lmsg bad'; msg.textContent = T('Invalid email address.', 'Indirizzo email non valido.'); inp.focus(); return; }
      go.disabled = inp.disabled = true; go.textContent = T('Checking…', 'Controllo…'); msg.className = 'lmsg'; msg.textContent = '';
      let r = null; try { r = await B.setAccount(email, IT ? 'it' : 'en'); } catch (e) {}
      go.disabled = inp.disabled = false; go.textContent = T('Continue', 'Continua');
      if (r && r.ok) { ACCOUNT = { email, valid: true }; close(true); }
      else { msg.className = 'lmsg bad'; msg.textContent = T('Invalid email address.', 'Indirizzo email non valido.'); inp.focus(); }
    };
    inp.addEventListener('keydown', e => { if (e.key === 'Enter') go.onclick(); else if (e.key === 'Escape' && cancelable) close(false); });
    setTimeout(() => inp.focus(), 50);
  });
}
async function ensureAccount() {
  await loadAccount();
  const le = LIC && String(LIC.email || '').trim().toLowerCase();  // email gia' data per la donazione: si usa quella
  if (!ACCOUNT.valid && le && EMAIL_RE.test(le)) { try { const r = await B.setAccount(le, IT ? 'it' : 'en'); if (r && r.ok) await loadAccount(); } catch (e) {} }
  for (let n = 0; !ACCOUNT.valid; n++) {
    if (await showEmailGate()) { await loadAccount(); if (!ACCOUNT.valid && n >= 1) { ACCOUNT.valid = true; break; } }
  }
}

// ---------------------------------------------------------------- licenza e donazione
// id del prodotto sul server e su PayPal: non cambiarlo, donazioni e sostenitori sono legati a questo
function donateURL(amount) {
  const em = LIC && LIC.email;
  return 'https://www.paypal.com/cgi-bin/webscr?cmd=_donations&business=' + encodeURIComponent('midsideaps' + '@' + 'gmail.com') + '&currency_code=EUR'
    + (amount ? '&amount=' + amount : '') + '&item_number=corista'
    + '&item_name=' + encodeURIComponent('Donation to MID SIDE APS for the CORISTA project' + (em ? ' - ' + em : ''))
    + (em ? '&custom=' + encodeURIComponent(em) : '') + '&notify_url=' + encodeURIComponent(LIC_URL + '?ipn=1');
}
function licStatus() {
  if (LIC && LIC.owner) return T('★ Licensed to the author', '★ Licenza dell\'autore');
  if (LIC && LIC.licensed) return LIC.label ? '♥ ' + LIC.label : T('♥ Supporter — thank you!', '♥ Sostenitore — grazie!');
  return H.app ? T('✓ Free · works completely (8-second wait when you start it)', '✓ Gratuito · funziona completamente (attesa di 8 secondi all\'avvio)')
    : T('✓ Free · works completely (8-second wait at each DAW start)', '✓ Gratuito · funziona completamente (attesa di 8 secondi a ogni avvio della DAW)');
}
async function licCheck(email) {
  email = String(email || '').trim().toLowerCase();
  if (!EMAIL_RE.test(email)) return { ok: false, error: T('Invalid email address.', 'Indirizzo email non valido.') };
  if (ACCOUNT.email !== email) B.setAccount(email, IT ? 'it' : 'en').then(r => { if (r && r.ok) ACCOUNT = { email, valid: true }; }).catch(() => {});
  if (isOwner(email)) { LIC = { email, licensed: true, owner: true, checked: new Date().toISOString() }; saveLic(); return { ok: true, msg: T('Welcome back, Feliciano: CORISTA is licensed to you.', 'Bentornato, Feliciano: CORISTA è licenziato a te.') }; }
  let j = null;
  try { const t = await B.licensePost({ action: 'status', email, product: 'corista', version: 'CORISTA ' + VERSION }); j = t ? JSON.parse(t) : null; } catch (e) {}
  if (!j) return { ok: false, error: T('An internet connection is needed to check the donation (once).', 'Serve una connessione a internet per controllare la donazione (una volta sola).') };
  const ok = !!(j.ok && (j.donor || (Array.isArray(j.products) && j.products.includes('corista'))));
  LIC = { email, licensed: ok, label: ok ? String(j.label || '').replace(/[^A-Za-z0-9 ,-]/g, '').slice(0, 90) : '', owner: false, checked: new Date().toISOString() }; saveLic();
  return ok ? { ok: true, msg: T('♥ Thank you! The support window will not appear any more.', '♥ Grazie! La finestra di sostegno non comparirà più.') }
    : { ok: false, error: T('No donation found yet for this email: PayPal can take a few minutes. Donated with another email? Write to Feliciano.', 'Nessuna donazione trovata per questa email: PayPal può impiegare qualche minuto. Hai donato con un\'altra email? Scrivi a Feliciano.') };
}

// ---------------------------------------------------------------- About (clic sul logo CORISTA)
function showAbout() {
  document.querySelector('.ovl.about')?.remove();
  const d = overlay('about'), c = el('div', 'acard');
  c.innerHTML = `<button class="x" title="${T('Close', 'Chiudi')}">✕</button>
    <div class="ahead"><img class="nlogo" src="symbol.svg" alt=""><h2>${T('ABOUT CORISTA', 'INFORMAZIONI SU CORISTA')}</h2></div>
    <table><tr><th>${T('Version', 'Versione')}</th><td>${esc(VERSION)}</td></tr>
    <tr><th>${T('License', 'Licenza')}</th><td>${T('Free and open source software · GNU AGPL-3.0. You may use it for commercial releases, study it, modify it and share it under the same license.',
      'Software libero e open source · GNU AGPL-3.0. Puoi usarlo per uscite commerciali, studiarlo, modificarlo e condividerlo con la stessa licenza.')}</td></tr>
    <tr><th>Email</th><td><span class="acem">${esc(ACCOUNT.email || '—')}</span> · <a class="acchg">${T('Change', 'Cambia')}</a></td></tr>
    <tr><th>${T('Status', 'Stato')}</th><td class="lst"></td></tr></table>
    <div class="lrow"><input type="email" class="lem" placeholder="${T('Email of your donation', 'Email della tua donazione')}" value="${esc((LIC && LIC.email) || ACCOUNT.email || '')}"><button class="chk">${T('CHECK', 'CONTROLLA')}</button><button class="don">♥ ${PRICE} €</button></div>
    <div class="lmsg"></div>
    <div class="links"><a data-u="${SITE_URL}">${T('Website', 'Sito')}</a> · <a data-u="https://felicianochiriaco.it/doc/${IT ? 'FCP-CORISTA_Manuale.pdf' : 'FCP-CORISTA_Manual.pdf'}">${T('Manual (PDF)', 'Manuale (PDF)')}</a> · <a data-u="${SITE_URL}#source">${T('Download the source code', 'Scarica il codice sorgente')}</a></div>
    <p class="dim">© 2026 Feliciano Chiriaco — Feliciano Chiriaco Plugins · MID SIDE APS<br>${T('Third-party components: Steinberg VST3 SDK (MIT), Microsoft WebView2 SDK on Windows (BSD-3). CORISTA is an original design: it is not affiliated with any other manufacturer.',
      'Componenti di terze parti: Steinberg VST3 SDK (MIT), Microsoft WebView2 SDK su Windows (BSD-3). CORISTA è un progetto originale e non è affiliato ad alcun altro produttore.')}</p>`;
  d.append(c);
  const st = () => { c.querySelector('.lst').textContent = licStatus() + (LIC && LIC.email ? ' — ' + LIC.email : ''); };
  st();
  const close = () => d.remove();
  c.querySelector('.x').onclick = close;
  d.addEventListener('pointerdown', e => { if (e.target === d) close(); });
  d.addEventListener('keydown', e => { if (e.key === 'Escape') close(); });
  c.querySelectorAll('a[data-u]').forEach(a => { a.onclick = () => B.openUrl(a.dataset.u); });
  c.querySelector('.acchg').onclick = async () => { if (await showEmailGate({ cancelable: true })) c.querySelector('.acem').textContent = ACCOUNT.email; };
  c.querySelector('.don').onclick = () => B.openUrl(donateURL(PRICE));
  const chk = c.querySelector('.chk'), msg = c.querySelector('.lmsg');
  chk.onclick = async () => {
    chk.disabled = true; chk.textContent = T('…', '…');
    const r = await licCheck(c.querySelector('.lem').value);
    chk.disabled = false; chk.textContent = T('CHECK', 'CONTROLLA');
    msg.className = 'lmsg ' + (r.ok ? 'ok' : 'bad'); msg.textContent = r.ok ? r.msg : r.error; st();
  };
  c.querySelector('.lem').addEventListener('keydown', e => { if (e.key === 'Enter') chk.onclick(); });
}

// ---------------------------------------------------------------- finestra di sostegno (nel plugin: prima apertura in ogni sessione della DAW)
function showNag() {
  return new Promise(done => {
    const d = overlay('nag'), c = el('div', 'ncard');
    c.innerHTML = `<img class="nlogo" src="symbol.svg" alt=""><h2>${T('Thank you for using CORISTA', 'Grazie per usare CORISTA')}</h2>
      <p>${T('CORISTA is free and open source (AGPL-3.0). If it helps your music, support it with a donation to MID SIDE APS, the association that funds Feliciano Chiriaco Plugins.',
        'CORISTA è libero e open source (AGPL-3.0). Se ti aiuta con la tua musica, sostienilo con una donazione a MID SIDE APS, l\'associazione che finanzia Feliciano Chiriaco Plugins.')}</p>
      <p><b>${T('Suggested donation: 20 €.', 'Donazione suggerita: 20 €.')}</b> ${T('All FCP software (VIXER, FLUID, PRECISION, CORISTA and the others): 30 € in a single donation.', 'Tutti i software FCP (VIXER, FLUID, PRECISION, CORISTA e gli altri): 30 € con una sola donazione.')}</p>
      <p class="nfree">${H.app ? T('CORISTA is free and works completely. If you haven\'t donated, this window only asks you to wait 8 seconds when you start it.', 'CORISTA è gratuito e funziona completamente. Se non hai donato, questa finestra ti chiede solo di aspettare 8 secondi all\'avvio.') : T("CORISTA is free and works completely. If you haven't donated, this window only asks you to wait 8 seconds each time you open your DAW.", 'CORISTA è gratuito e funziona completamente. Se non hai donato, questa finestra ti chiede solo di aspettare 8 secondi ogni volta che apri la DAW.')}</p>
      <div class="ncount"><svg viewBox="0 0 44 44"><circle cx="22" cy="22" r="19" class="nbg"/><circle cx="22" cy="22" r="19" class="nfg"/></svg><b>${NAG_S}</b></div>
      <div class="nbtns"><button class="don">♥ ${PRICE} € · CORISTA</button><button class="ghost all">♥ ${PRICE_ALL} € · ${T('All FCP', 'Tutto FCP')}</button><button class="ghost oth">${T('Another amount', 'Altro importo')}</button><button class="go" hidden>${T('Continue', 'Continua')}</button></div>
      <div class="nfoot">${T('With a donation of at least 20 € (same email you enter in About) this window no longer appears.', 'Con una donazione di almeno 20 € (con la stessa email che inserisci in Informazioni) questa finestra non compare più.')} <a class="lnk">${T('Already donated?', 'Hai già donato?')}</a></div>`;
    d.append(c);
    c.querySelector('.don').onclick = () => B.openUrl(donateURL(PRICE));
    c.querySelector('.all').onclick = () => B.openUrl(donateURL(PRICE_ALL));
    c.querySelector('.oth').onclick = () => B.openUrl(donateURL());
    const close = () => { if (!d.isConnected) return; d.remove(); B.nagDone(); done(); };
    d.__close = close; // la risposta del server arrivata tardi (autoSupporter) chiude la finestra
    c.querySelector('.go').onclick = close;
    c.querySelector('.lnk').onclick = () => { close(); showAbout(); };
    let n = NAG_S;
    const tick = () => {
      if (!d.isConnected) return;
      c.querySelector('.ncount b').textContent = n > 0 ? n : '✓';
      c.querySelector('.nfg').style.strokeDashoffset = String(119.4 * (n / NAG_S));
      if (n <= 0) { c.querySelector('.ncount').classList.add('done'); const g = c.querySelector('.go'); g.hidden = false; g.focus(); return; }
      n--; setTimeout(tick, 1000);
    };
    tick();
  });
}

// 13/12/2026: all'apertura CORISTA chiede da solo se l'email e' di un supporter (prima serviva "Controlla" in Informazioni).
// Scrive solo le risposte positive: senza rete resta tutto com'e'. Chi ha gia' la scritta la ricontrolla in sottofondo, al massimo una volta
// ogni 12 ore. Per gli altri si aspettano 4 secondi; se la risposta arriva dopo vale lo stesso e chiude la finestra di sostegno.
async function autoSupporter() {
  if (LIC && LIC.owner) return;
  const known = !!(LIC && LIC.licensed && LIC.label);
  if (known && Math.abs(Date.now() - Date.parse(LIC.checked || 0)) < 12 * 3600e3) return;
  const email = String((LIC && LIC.licensed && LIC.email) || ACCOUNT.email || '').trim().toLowerCase(); if (!email || !B.licensePost) return;
  const ask = (async () => {
    try {
      const t = await B.licensePost({ action: 'status', email, product: 'corista', version: 'CORISTA ' + VERSION }), j = t ? JSON.parse(t) : null;
      if (!j || !(j.ok && (j.donor || (Array.isArray(j.products) && j.products.includes('corista'))))) return;
      const label = String(j.label || '').replace(/[^A-Za-z0-9 ,-]/g, '').slice(0, 90);
      LIC = { email, licensed: true, label: label || (LIC && LIC.email === email && LIC.label) || '', owner: false, checked: new Date().toISOString() }; saveLic();
      const nag = document.querySelector('.ovl.nag'); if (nag && nag.__close) nag.__close();
    } catch (e) {}
  })();
  if (!known) await Promise.race([ask, new Promise(r => setTimeout(r, 4000))]);
}
// ---------------------------------------------------------------- avvio: prima l'email, poi il sostegno (se dovuto)
(async () => {
  try { const t = await store('license'); if (t) LIC = JSON.parse(t); } catch (e) {}
  if (LIC && LIC.email && isOwner(LIC.email)) { LIC.licensed = true; LIC.owner = true; }
  try { const i = await B.info(); if (i && i.version) { VERSION = i.version; if (typeof showIo === 'function') showIo(); } } catch (e) {}
  const brand = document.querySelector('.brand');
  brand.style.cursor = 'pointer'; brand.title = T('About CORISTA', 'Informazioni su CORISTA');
  brand.onclick = showAbout;
  await ensureAccount();
  await autoSupporter();
  if (!(LIC && LIC.email) && isOwner(ACCOUNT.email)) { LIC = { email: ACCOUNT.email, licensed: true, owner: true, checked: new Date().toISOString() }; saveLic(); }
  let nagDue = !(LIC && LIC.licensed);
  if (nagDue) { try { nagDue = !(await B.nagState()); } catch (e) {} }
  if (nagDue && !window.__noNag) await showNag();
  window.__fcpStartDone = true;
})();

// ---------------------------------------------------------------- guida a riquadri della prima apertura (guide.js, uguale in tutti i software FCP)
// parte dopo l'email e la finestra di sostegno; si vede una volta (file guide.json), poi si riapre col ?.
if (window.FCPGuide) {
  const t0 = Date.now();
  FCPGuide.init({
    accent: 'var(--co)', lang: () => IT ? 'it' : 'en',
    load: () => store('guide'), save: v => storeSet('guide', v),
    busy: () => !!document.querySelector('.ovl') || (!window.__fcpStartDone && Date.now() - t0 < 20000),
    steps: [
    { sel: null, t: ['Welcome to CORISTA', 'Benvenuto in CORISTA'], x: ['Pitch editing with an assistant: the voice is a ribbon that follows the sung pitch, and under each note is the pitch it will land on. The ? button shows the shortcuts and opens this guide again.', 'Editor di intonazione con assistente: la voce e\' un nastro che segue l\'altezza cantata, e sotto ogni nota c\'e\' l\'altezza d\'arrivo. Il pulsante ? mostra le scorciatoie e riapre questa guida.'] },
    { sel: '#cap', t: ['Capture the voice', 'Cattura la voce'], x: ['Press it and play the track in the DAW: CORISTA records the voice and finds the notes.', 'Premilo e suona la traccia nella DAW: CORISTA registra la voce e trova le note.'] },
    { sel: '#live', t: ['LIVE', 'LIVE'], x: ['Real-time correction while you sing or play, without capturing first.', 'Correzione in tempo reale mentre canti o suoni, senza catturare prima.'] },
    { sel: 'aside section:first-child', t: ['Key and scale', 'Tonalita\' e scala'], x: ['The key of the song: choose it, or let CORISTA find it from the voice.', 'La tonalita\' del brano: sceglila, o lascia che CORISTA la trovi dalla voce.'] },
    { sel: ['#hAi', '#style', '#knobs', '#run'], t: ['The assistant', 'L\'assistente'], x: ['Choose the style (natural, modern, hard) and press the button: the assistant corrects the notes that need it and leaves the rest as sung.', 'Scegli lo stile (naturale, moderno, duro) e premi il pulsante: l\'assistente corregge le note che ne hanno bisogno e lascia il resto come cantato.'] },
    { sel: '#stage', t: ['The editor', 'L\'editor'], x: ['Drag a note up or down to change its pitch, drag its edges to move it in time. Wheel and + / − zoom, FIT shows everything.', 'Trascina una nota su o giu\' per cambiarne l\'altezza, trascina i bordi per spostarla nel tempo. Rotella e + / − fanno lo zoom, FIT mostra tutto.'] },
    { sel: 'footer', t: ['Touch-ups', 'Ritocchi'], x: ['The controls of the selected note: pitch, vibrato, drift, formant, level.', 'I comandi della nota selezionata: altezza, vibrato, deriva, formante, livello.'] },
    { sel: '#ab', t: ['Compare', 'Confronta'], x: ['Switch between the corrected and the original voice. Undo and redo are next to it.', 'Passa dalla voce corretta all\'originale. Annulla e ripeti sono accanto.'] }
    ]
  });
  const gb = document.getElementById('guideBtn'); if (gb) gb.onclick = () => FCPGuide.open();
}
