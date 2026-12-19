// FCP CORISTA · app autonoma: quello che l'interfaccia del plugin (../ui) non ha. Si carica sopra quella pagina (main.js) e
// non la tocca quando gira nel plugin: file (apri, salva, esporta), trasporto (play, posizione, ciclo), niente CAPTURE e LIVE.
// Usa le funzioni globali dell'editor (S, V, T, layout, showTip...). Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
'use strict';
(() => {
  const A = window.coristaApp, MODK = A.mac ? '⌘' : 'Ctrl+';
  let doc = null, looping = false;
  document.body.classList.add('app');
  const bar = el('div', 'grp', '<button id="aOpen" class="tx"></button><button id="aSave" class="tx"></button><button id="aSaveAs" class="tx"></button><button id="aExp" class="tx"></button>');
  const tr = el('div', 'grp', '<button id="aBack" class="ic">&#9198;</button><button id="aPlay" class="ic">&#9654;</button><button id="aLoop" class="ic">&#128257;&#xFE0E;</button><em id="aTime">0:00.0</em>');
  $('.brand').after(bar, tr);
  const tip = (b, f) => { b.onpointerenter = () => showTip(f(), b); b.onpointerleave = hideTip; };
  tip($('#aOpen'), () => T('Open an audio file or a session', 'Apri un file audio o una sessione') + ' (' + MODK + 'O)');
  tip($('#aSave'), () => T('Save the session (.corista): audio, notes and every change, in one file you can send to anyone', 'Salva la sessione (.corista): audio, note e ogni modifica, in un file solo che puoi mandare a chiunque') + ' (' + MODK + 'S)');
  tip($('#aSaveAs'), () => T('Save the session with another name or somewhere else', 'Salva la sessione con un altro nome o in un\'altra cartella') + ' (⇧' + MODK + 'S)');
  tip($('#aExp'), () => T('Export the tuned audio (WAV) or the notes (MIDI)', 'Esporta l\'audio intonato (WAV) o le note (MIDI)') + ' (WAV: ' + MODK + 'E)');
  tip($('#aPlay'), () => T('Play / pause (space)', 'Play / pausa (spazio)'));
  tip($('#aBack'), () => T('Back to the start', 'Torna all\'inizio'));
  tip($('#aLoop'), () => T('Repeat: the selected notes, or the whole file', 'Ripeti: le note scelte, o tutto il file'));

  const transport = c => A.transport(c);
  const play = () => { if (doc) transport({ cmd: 'play', on: !S.t.play }); };
  const loopRange = () => {
    const l = selected();
    return l.length ? { a: Math.max(0, Math.min(...l.map(q => q.c.start + q.n.os)) - 0.1), b: Math.max(...l.map(q => q.c.start + q.n.oe)) + 0.1 } : { a: 0 };
  };
  $('#aOpen').onclick = () => A.open(); $('#aSave').onclick = () => A.save(); $('#aSaveAs').onclick = () => A.saveAs(); $('#aExp').onclick = () => A.exportMenu();
  $('#aPlay').onclick = play; $('#aBack').onclick = () => transport({ cmd: 'seek', t: 0 });
  $('#aLoop').onclick = () => { looping = !looping; $('#aLoop').classList.toggle('on', looping); transport(Object.assign({ cmd: 'loop', on: looping }, loopRange())); };
  // il cursore dell'editor e' anche la posizione di lettura
  const cursor = V.cursor;
  V.cursor = t => { cursor(t); transport({ cmd: 'seek', t: Math.max(0, t) }); };
  addEventListener('keydown', e => {
    if (e.code !== 'Space' || e.metaKey || e.ctrlKey || e.altKey || document.querySelector('.ovl')) return;
    const a = document.activeElement; if (a && /^(SELECT|TEXTAREA)$|^INPUT$/.test(a.tagName) && a.type !== 'range') return;
    e.preventDefault(); e.stopPropagation(); if (!e.repeat) play();
  }, true);

  // un file trascinato nella finestra si apre (in una finestra sua se questa ne ha gia' uno)
  const drop = e => {
    e.preventDefault(); e.stopPropagation(); $('#drop').style.display = 'none';
    for (const f of e.dataTransfer.files) { const p = A.pathForFile(f); if (p) A.openPath(p); }
  };
  addEventListener('dragover', e => e.preventDefault()); addEventListener('drop', drop);
  $('#stage').ondrop = drop;

  // schermata vuota e scritte senza DAW
  layout = () => {
    const e = $('#empty'), has = [...S.clips.values()].some(c => c.ready || c.pitch);
    e.style.display = has ? 'none' : 'flex';
    const h = doc ? T('<h2>Listening to the file…</h2>', '<h2>Ascolto il file…</h2>')
      : T('<h2>Open a voice or an instrument</h2><button class="tx" id="aBig">Open a file…</button><p>Or drop it here. WAV, AIFF, MP3, FLAC, or a CORISTA session.<br>The assistant finds the key and tunes the notes; then you retouch them by hand.<br>Every file has its own window.</p>',
          '<h2>Apri una voce o uno strumento</h2><button class="tx" id="aBig">Apri un file…</button><p>Oppure trascinalo qui. WAV, AIFF, MP3, FLAC, o una sessione di CORISTA.<br>L\'assistente trova la tonalità e intona le note; poi le ritocchi a mano.<br>Ogni file ha la sua finestra.</p>');
    if (e.dataset.h !== h) { e.dataset.h = h; e.innerHTML = h; const b = e.querySelector('#aBig'); if (b) b.onclick = () => A.open(); }
    $('#drop').textContent = T('Drop it to open it', 'Lascia qui il file per aprirlo');
    $('#follow').textContent = T('Follow', 'Segui');
    $('#aOpen').textContent = T('Open', 'Apri'); $('#aSave').textContent = T('Save', 'Salva'); $('#aSaveAs').textContent = T('Save as…', 'Salva con nome…'); $('#aExp').textContent = T('Export ▾', 'Esporta ▾');
    $('#aSave').disabled = $('#aSaveAs').disabled = $('#aExp').disabled = $('#aPlay').disabled = $('#aBack').disabled = $('#aLoop').disabled = !doc;
  };
  const opened = d => { doc = d; layout(); };
  A.onApp(ev => {
    if (ev.ev === 'opened') opened(ev);
    else if (ev.ev === 'saved') say(T('Session saved: ', 'Sessione salvata: ') + ev.path, 6000);
  });
  A.doc().then(d => { if (d) opened(d); else layout(); });
  $('#lang').addEventListener('click', () => layout());

  const time = t => { t = Math.max(0, t || 0); return Math.floor(t / 60) + ':' + (t % 60).toFixed(1).padStart(4, '0'); };
  let was = '';
  setInterval(() => {
    const k = !!S.t.play + time(S.t.pos);
    if (k === was) return; was = k;
    $('#aTime').textContent = time(S.t.pos); $('#aPlay').innerHTML = S.t.play ? '&#10074;&#10074;' : '&#9654;'; $('#aPlay').classList.toggle('on', !!S.t.play);
  }, 60);
  layout();
})();
