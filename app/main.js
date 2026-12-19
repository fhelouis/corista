// FCP CORISTA · app autonoma (Electron). L'audio non gira qui: e' il servizio nativo `coristad` (C++, lo stesso nucleo del
// plugin), figlio dell'app, con comandi ed eventi a righe JSON su stdin/stdout; se l'app si chiude, coristad vede stdin chiuso
// ed esce. Una finestra per ogni file, ognuna col suo servizio: si possono tenere aperti piu' file insieme.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
// avvio in sviluppo (da CORISTA/app, dopo "make build/coristad"): ../../VIXER/FCP-VIXER-app/node_modules/electron/dist/Electron.app/Contents/MacOS/Electron .
// prova automatica con finestra: CORISTA_SELFTEST=<cartella> CORISTA_SELFTEST_FILE=<file.wav> (CORISTA_NULL_AUDIO=1: senza scheda audio)
'use strict';
const { app, BrowserWindow, ipcMain, dialog, shell, Menu, net } = require('electron');
const { spawn } = require('child_process');
const fs = require('fs'), path = require('path');

app.setName('FCP CORISTA');
if (process.env.CORISTA_USERDATA) app.setPath('userData', process.env.CORISTA_USERDATA);
const SELFTEST = process.env.CORISTA_SELFTEST || '';
const LIC_URL = 'https://script.google.com/macros/s/AKfycbzcNs9qtD67_cmCjNOPdhsZIZLbBZHByu_RTJFM9QLEScBsRMWdf1kpXIr1FefgTRA/exec';
const MESSAGES_URL = 'https://felicianochiriaco.it/factory/messages.json';
const EXT = process.platform === 'darwin' ? ['wav', 'wave', 'aif', 'aiff', 'aifc', 'mp3', 'm4a', 'aac', 'mp4', 'flac', 'caf'] : ['wav', 'wave', 'mp3', 'flac'];
const res = (...p) => app.isPackaged ? path.join(process.resourcesPath, ...p) : null;
const uiDir = () => res('ui') || path.join(__dirname, '..', 'ui');
function servicePath() {
  const exe = process.platform === 'win32' ? 'coristad.exe' : 'coristad';
  if (app.isPackaged) return res(exe);
  const cross = path.join(__dirname, '..', 'build', process.platform === 'win32' ? 'win-x64' : 'linux-x64', exe);
  return process.platform === 'darwin' ? path.join(__dirname, '..', 'build', exe) : cross;
}
const sharedDir = () => process.env.FCP_CORISTA_DIR || path.join(app.getPath('appData'), 'FCP CORISTA');
const storeFile = n => ['lang', 'license', 'presets', 'msgseen'].includes(n) ? path.join(sharedDir(), n + '.json') : null;

const WINS = new Map();  // BrowserWindow -> stato
const pending = [];      // file da aprire arrivati prima che l'app fosse pronta
let nagShown = false, nextReply = 1;
// comandi dell'interfaccia che cambiano il lavoro (per chiedere di salvarlo)
const CHANGES = new Set(['edit', 'split', 'merge', 'paste', 'add', 'assist', 'key', 'undo', 'redo', 'mode', 'remove']);

const stateOf = e => WINS.get(BrowserWindow.fromWebContents(e.sender));
const toPage = (w, channel, data) => { if (!w.win.isDestroyed()) w.win.webContents.send(channel, data); };
function write(w, o) { if (w.child && w.child.stdin.writable) w.child.stdin.write(JSON.stringify(o) + '\n'); }
function setDirty(w, on) { w.dirty = on; if (!w.win.isDestroyed()) { w.win.setDocumentEdited?.(on); title(w); } }
function title(w) { w.win.setTitle(w.name ? (w.dirty && process.platform !== 'darwin' ? '• ' : '') + w.name + ' – FCP CORISTA' : 'FCP CORISTA'); }

function onLine(w, line) {
  let ev; try { ev = JSON.parse(line); } catch (e) { return; }
  if (ev.type !== 'app') return toPage(w, 'co-event', ev);
  if (ev.ev === 'reply') { const r = w.replies.get(ev.id); if (r) { w.replies.delete(ev.id); r(ev.data); } return; }
  if (ev.ev === 'opened') {
    w.doc = ev; w.name = ev.kind === 'session' ? path.basename(ev.path) : ev.name;
    w.session = ev.kind === 'session' ? ev.path : '';
    w.win.setRepresentedFilename?.(ev.path); app.addRecentDocument(ev.path);
    setDirty(w, false);
  } else if (ev.ev === 'saved') {
    w.session = ev.path; w.name = path.basename(ev.path); app.addRecentDocument(ev.path); setDirty(w, false);
    if (w.closeAfterSave) { w.closeAfterSave = false; w.win.close(); return; }
  } else if (ev.ev === 'error') {
    if (ev.cmd === 'open') w.loading = false;
    if (ev.cmd === 'save') w.closeAfterSave = false;
    if (!SELFTEST && ev.cmd !== 'audio') dialog.showMessageBox(w.win, { type: 'warning', message: ev.message });
  }
  toPage(w, 'co-app', ev);
  for (const f of w.waiters.splice(0)) f(ev);
}
function startService(w) {
  const exe = servicePath();
  if (!fs.existsSync(exe)) { dialog.showErrorBox('FCP CORISTA', 'coristad not found: ' + exe); return; }
  const child = w.child = spawn(exe, process.env.CORISTA_NULL_AUDIO ? ['--null-output'] : [], { stdio: ['pipe', 'pipe', 'inherit'], windowsHide: true, env: { ...process.env, FCP_CORISTA_DIR: sharedDir() } });
  let buf = '';
  child.stdin.on('error', () => {});
  child.stdout.setEncoding('utf8');
  child.stdout.on('data', d => { buf += d; let i; while ((i = buf.indexOf('\n')) >= 0) { const l = buf.slice(0, i); buf = buf.slice(i + 1); if (l) onLine(w, l); } });
  child.on('exit', () => {
    w.child = null;
    if (w.win.isDestroyed()) return;
    dialog.showMessageBox(w.win, { type: 'error', message: 'The CORISTA audio engine stopped. Open the file again.' }).then(() => { setDirty(w, false); w.win.close(); });
  });
}

function createWindow(file) {
  const last = BrowserWindow.getFocusedWindow(), b = last && last.getBounds();
  const win = new BrowserWindow({
    ...(b ? { x: b.x + 28, y: b.y + 28 } : {}),
    width: 1280, height: 800, minWidth: 900, minHeight: 520, backgroundColor: '#13111B', title: 'FCP CORISTA', show: !SELFTEST,
    ...(process.platform === 'darwin' ? {} : { autoHideMenuBar: true, icon: res('icon.png') || path.join(__dirname, 'build', 'icon.png') }),
    webPreferences: { preload: path.join(__dirname, 'preload.js'), contextIsolation: true, nodeIntegration: false, sandbox: true }
  });
  const w = { win, child: null, doc: null, name: '', session: '', dirty: false, loading: false, replies: new Map(), waiters: [], closeAfterSave: false };
  WINS.set(win, w);
  startService(w);
  win.on('page-title-updated', e => e.preventDefault());
  win.webContents.setWindowOpenHandler(({ url }) => { if (/^https:\/\//.test(url)) shell.openExternal(url); return { action: 'deny' }; });
  win.webContents.on('will-navigate', e => e.preventDefault());
  win.webContents.on('did-finish-load', async () => {
    await win.webContents.insertCSS(fs.readFileSync(path.join(__dirname, 'appui.css'), 'utf8'));
    await win.webContents.executeJavaScript(fs.readFileSync(path.join(__dirname, 'appui.js'), 'utf8'));
    if (file) openInto(w, file);
  });
  win.loadFile(path.join(uiDir(), 'index.html'));
  win.on('close', e => {
    if (SELFTEST || !w.dirty || !w.child) return;
    const r = dialog.showMessageBoxSync(win, { type: 'question', message: 'Save the changes to ' + w.name + '?', detail: 'A CORISTA session keeps the audio and every note as you left it.', buttons: ['Save', 'Don\'t save', 'Cancel'], defaultId: 0, cancelId: 2 });
    if (r === 1) return;
    e.preventDefault();
    if (r === 0) { w.closeAfterSave = true; save(w); }
  });
  win.on('closed', () => {
    WINS.delete(win);
    const c = w.child; if (!c) return;
    try { c.stdin.end(); } catch (e) {}
    setTimeout(() => { if (c.exitCode === null) try { c.kill(); } catch (e) {} }, 3000);
  });
  return w;
}
function openInto(w, file) { w.loading = true; write(w, { cmd: 'open', path: file }); }
// un file per finestra: se quella davanti e' vuota va li', se il file e' gia' aperto si mostra, altrimenti finestra nuova
function openFile(file, from) {
  if (!app.isReady()) { pending.push(file); return; }
  for (const w of WINS.values()) if (w.doc && w.doc.path === file) { w.win.focus(); return; }
  const w = from || WINS.get(BrowserWindow.getFocusedWindow()) || [...WINS.values()].find(x => !x.loading);
  if (w && !w.loading && !w.win.isDestroyed()) openInto(w, file); else createWindow(file);
}
async function openDialog(w) {
  const r = await dialog.showOpenDialog(w ? w.win : undefined, { title: 'Open audio or session', properties: ['openFile', 'multiSelections'], filters: [{ name: 'Audio and CORISTA sessions', extensions: [...EXT, 'corista'] }] });
  if (!r.canceled) for (const f of r.filePaths) openFile(f, w);
}
const baseName = w => path.join(path.dirname(w.doc.path), path.parse(w.doc.path).name);
async function save(w, as) {
  if (!w || !w.doc) return;
  let p = !as && w.session;
  if (!p) {
    const r = await dialog.showSaveDialog(w.win, { title: 'Save session', defaultPath: baseName(w) + '.corista', filters: [{ name: 'CORISTA session', extensions: ['corista'] }] });
    if (r.canceled) { w.closeAfterSave = false; return; }
    p = r.filePath;
  }
  write(w, { cmd: 'save', path: p });
}
async function exportAs(w, kind) {
  if (!w || !w.doc) return;
  const ext = kind === 'midi' ? 'mid' : 'wav';
  const r = await dialog.showSaveDialog(w.win, { title: 'Export ' + ext.toUpperCase(), defaultPath: baseName(w) + ' tuned.' + ext, filters: [{ name: ext.toUpperCase(), extensions: [ext] }] });
  if (!r.canceled) write(w, { cmd: 'export', kind, path: r.filePath });
}

ipcMain.handle('co-send', (e, cmd) => {
  const w = stateOf(e); if (!w || !cmd || typeof cmd !== 'object' || cmd.cmd) return;
  if (cmd.type === 'export') return exportAs(w, cmd.kind);  // i pulsanti Esporta dell'editor: si sceglie dove
  if (CHANGES.has(cmd.type) && !(cmd.type === 'assist' && cmd.run === false) && w.doc) setDirty(w, true);
  write(w, cmd);
});
ipcMain.handle('co-doc', e => stateOf(e)?.doc || null);
ipcMain.handle('co-open', e => openDialog(stateOf(e)));
ipcMain.handle('co-open-path', (e, p) => { if (typeof p === 'string' && [...EXT, 'corista'].includes(path.extname(p).slice(1).toLowerCase())) openFile(p, stateOf(e)); });
ipcMain.handle('co-save', e => save(stateOf(e)));
ipcMain.handle('co-save-as', e => save(stateOf(e), true));
ipcMain.handle('co-export-menu', e => {  // il pulsante Esporta: audio intonato o note
  const w = stateOf(e); if (!w || !w.doc) return;
  Menu.buildFromTemplate([{ label: 'WAV…', click: () => exportAs(w, 'wav') }, { label: 'MIDI…', click: () => exportAs(w, 'midi') }]).popup({ window: w.win });
});
ipcMain.handle('co-export', (e, kind) => exportAs(stateOf(e), kind));
ipcMain.handle('co-transport', (e, c) => { const w = stateOf(e); if (w && c && ['play', 'seek', 'loop'].includes(c.cmd)) write(w, c); });
const ask = (e, o) => new Promise(done => { const w = stateOf(e); if (!w || !w.child) return done(null); const id = nextReply++; w.replies.set(id, done); write(w, { ...o, id }); setTimeout(() => { if (w.replies.delete(id)) done(null); }, 15000); });
ipcMain.handle('co-account', async e => (await ask(e, { cmd: 'account' })) || { email: '', valid: false });
ipcMain.handle('co-set-account', async (e, email, lang) => (await ask(e, { cmd: 'setAccount', email: String(email), lang: String(lang) })) || { ok: false, error: 'failed' });
ipcMain.handle('co-version', () => app.getVersion() + ' (app)');
ipcMain.handle('co-nag-state', () => nagShown || !!SELFTEST);
ipcMain.handle('co-nag-done', () => { nagShown = true; });
ipcMain.handle('co-store-get', (e, n) => { try { return fs.readFileSync(storeFile(n), 'utf8'); } catch (x) { return null; } });
ipcMain.handle('co-store-set', (e, n, text) => { try { const f = storeFile(n); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f + '.tmp', String(text)); fs.renameSync(f + '.tmp', f); return true; } catch (x) { return false; } });
const text = async (url, opt, ms) => { const c = new AbortController(), t = setTimeout(() => c.abort(), ms); try { const r = await net.fetch(url, { ...opt, signal: c.signal }); return r.ok ? await r.text() : null; } catch (e) { return null; } finally { clearTimeout(t); } };
ipcMain.handle('co-license', (e, body) => text(LIC_URL, { method: 'POST', headers: { 'Content-Type': 'text/plain;charset=utf-8' }, body: JSON.stringify(body) }, 10000));
ipcMain.handle('co-messages', () => process.env.FCP_NOMSG ? null : text(MESSAGES_URL, {}, 6000));
ipcMain.handle('co-open-url', (e, u) => { if (/^https:\/\//.test(String(u))) shell.openExternal(String(u)); });

function buildMenu() {
  const isMac = process.platform === 'darwin';
  const win = () => WINS.get(BrowserWindow.getFocusedWindow());
  const key = (k, shift) => () => win()?.win.webContents.executeJavaScript(`window.__key({key:'${k}',meta:true,shift:${!!shift},alt:false})`);
  Menu.setApplicationMenu(Menu.buildFromTemplate([
    ...(isMac ? [{ role: 'appMenu' }] : []),
    { label: 'File', submenu: [
      { label: 'New Window', accelerator: 'CmdOrCtrl+N', click: () => createWindow() },
      { label: 'Open…', accelerator: 'CmdOrCtrl+O', click: () => openDialog(win()) },
      ...(isMac ? [{ role: 'recentDocuments', submenu: [{ role: 'clearRecentDocuments' }] }] : []),
      { type: 'separator' },
      { label: 'Save Session', accelerator: 'CmdOrCtrl+S', click: () => save(win()) },
      { label: 'Save Session As…', accelerator: 'Shift+CmdOrCtrl+S', click: () => save(win(), true) },
      { label: 'Export WAV…', accelerator: 'CmdOrCtrl+E', click: () => exportAs(win(), 'wav') },
      { label: 'Export MIDI…', click: () => exportAs(win(), 'midi') },
      { type: 'separator' }, isMac ? { role: 'close' } : { role: 'quit' }] },
    { label: 'Edit', submenu: [
      { label: 'Undo', accelerator: 'CmdOrCtrl+Z', click: key('z') },
      { label: 'Redo', accelerator: 'Shift+CmdOrCtrl+Z', click: key('z', true) },
      { type: 'separator' }, { role: 'cut' }, { role: 'copy' }, { role: 'paste' }, { role: 'selectAll' }] },
    { label: 'View', submenu: [{ role: 'togglefullscreen' }, { role: 'toggleDevTools' }] },
    { role: 'windowMenu' }
  ]));
}

async function selftest(w) {
  const out = SELFTEST, js = c => w.win.webContents.executeJavaScript(c), wait = ms => new Promise(r => setTimeout(r, ms));
  const until = name => new Promise((ok, no) => { const t = setTimeout(() => no(new Error('timeout ' + name)), 180000); const f = ev => { if (ev.ev === name || ev.ev === 'error') { clearTimeout(t); ok(ev); } else w.waiters.push(f); }; w.waiters.push(f); });
  const shot = async n => fs.writeFileSync(path.join(out, n), (await w.win.webContents.capturePage()).toPNG());
  const result = {};
  fs.mkdirSync(out, { recursive: true });
  try {
    let p = until('opened'); openInto(w, process.env.CORISTA_SELFTEST_FILE); result.opened = await p;
    p = until('idle'); write(w, { cmd: 'wait' }); await p; await wait(1200); await shot('1-open.png');
    await js('document.querySelector("#aPlay").click()'); await wait(900); await shot('2-play.png');
    result.playing = await js('({ play: S.t.play, pos: S.t.pos, notes: [...S.clips.values()].reduce((s, c) => s + (c.notes || []).length, 0) })');
    await js('document.querySelector("#aPlay").click()');
    p = until('exported'); write(w, { cmd: 'export', kind: 'wav', path: path.join(out, 'export.wav') }); result.exported = await p;
    w.win.setContentSize(900, 560); await wait(700); await shot('3-small.png');
    result.ok = result.exported.ev === 'exported' && result.playing.notes > 0;
  } catch (e) { result.ok = false; result.error = String(e && e.stack || e); }
  fs.writeFileSync(path.join(out, 'selftest.json'), JSON.stringify(result, null, 1));
  app.exit(result.ok ? 0 : 1);
}

app.on('open-file', (e, p) => { e.preventDefault(); openFile(p); });
const argFiles = argv => argv.slice(app.isPackaged ? 1 : 2).filter(a => !a.startsWith('-') && fs.existsSync(a)).map(a => path.resolve(a));
if (!SELFTEST && !app.requestSingleInstanceLock()) app.quit();
else {
  app.on('second-instance', (e, argv) => { const f = argFiles(argv); if (f.length) f.forEach(x => openFile(x)); else createWindow(); });
  app.whenReady().then(() => {
    buildMenu();
    const files = [...pending.splice(0), ...(process.platform === 'darwin' ? [] : argFiles(process.argv))];
    const first = createWindow(files.shift());
    files.forEach(f => createWindow(f));
    if (SELFTEST) first.win.webContents.once('did-finish-load', () => setTimeout(() => selftest(first), 1500));
  });
}
app.on('activate', () => { if (app.isReady() && !WINS.size) createWindow(); });
app.on('window-all-closed', () => app.quit());
