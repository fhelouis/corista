// FCP CORISTA - immagini per manuali, sito e Factory (shots/corista-<nome>-<lingua>.jpg) dal pannello vero (ui/index.html),
// che fuori dal plugin usa il motore finto di ui/mock.js. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
// Uso (dalla cartella CORISTA):
//   ../VIXER/FCP-VIXER-app/node_modules/electron/dist/Electron.app/Contents/MacOS/Electron docs/manuale/screenshots.js
const { app, BrowserWindow } = require('electron');
const path = require('path'), fs = require('fs');
const out = path.join(__dirname, 'shots');
const ui = 'file://' + path.join(__dirname, '..', '..', 'ui', 'index.html');
// nome: [parte dopo # (vedi ui/mock.js), codice da eseguire nella pagina]
const SHOTS = {
  window: ['', ''],
  edit: ['', "window.__key({key:'ArrowRight', code:'ArrowRight', preventDefault(){}, stopPropagation(){}, target:document.body});"],
  chords: ['chords', ''],
  live: ['live', ''],
};
const wait = ms => new Promise(r => setTimeout(r, ms));
app.on('window-all-closed', () => {});
app.whenReady().then(async () => {
  fs.mkdirSync(out, { recursive: true });
  for (const lang of ['it', 'en']) {
    for (const [name, [hash, code]] of Object.entries(SHOTS)) {
      const w = new BrowserWindow({ width: 1180, height: 720, useContentSize: true, show: false, backgroundColor: '#13111B' });
      await w.loadURL(ui + (hash ? '#' + hash : ''));
      await w.webContents.executeJavaScript(`localStorage.setItem('corista.email','demo@example.com'); localStorage.setItem('corista.lang','${lang}'); sessionStorage.setItem('corista.nag','1'); void 0`);
      await new Promise(r => { w.webContents.once('did-finish-load', r); w.webContents.reload(); });
      await wait(2500);
      if (code) await w.webContents.executeJavaScript(code + ' void 0');
      await wait(1500);
      fs.writeFileSync(path.join(out, `corista-${name}-${lang}.jpg`), (await w.webContents.capturePage()).toJPEG(90));
      console.log('shot', name, lang);
      await w.webContents.executeJavaScript('localStorage.clear(); sessionStorage.clear(); void 0');
      w.destroy();
    }
  }
  app.quit();
});
