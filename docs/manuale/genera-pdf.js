// FCP CORISTA · crea i PDF dei manuali e delle guide rapide (IT, EN) dalle pagine HTML di questa cartella, con i caratteri dei
// manuali FCP (Raleway, Inter: VIXER/manual/fonts) e il logo del brand kit (VIXER/brand/corista/corista-logo-dark.svg).
// Le immagini (shots/) si rifanno con docs/manuale/screenshots.js. Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
// Prima: python3 -I docs/manuale/genera-html.py e docs/manuale/screenshots.js (le immagini).
// Uso (dalla cartella CORISTA):
//   ../VIXER/FCP-VIXER-app/node_modules/electron/dist/Electron.app/Contents/MacOS/Electron docs/manuale/genera-pdf.js
const { app, BrowserWindow } = require('electron'); const fs = require('fs'), path = require('path');
const D = __dirname, V = path.join(D, '..', '..', '..', 'VIXER'), M = path.join(V, 'manual');
const VERSION = '1.0';
app.on('window-all-closed', () => {});
app.whenReady().then(async () => {
  try {
    const ff = (fam, wt, f) => `@font-face{font-family:'${fam}';font-weight:${wt};src:url(data:font/woff2;base64,${fs.readFileSync(path.join(M, 'fonts', f)).toString('base64')}) format('woff2')}\n`;
    const fonts = ff('Raleway', 600, 'raleway-latin-600-normal.woff2') + ff('Raleway', 700, 'raleway-latin-700-normal.woff2') + ff('Inter', 400, 'inter-latin-400-normal.woff2') + ff('Inter', 500, 'inter-latin-500-normal.woff2') + ff('Inter', 600, 'inter-latin-600-normal.woff2');
    const logo = fs.readFileSync(path.join(V, 'brand', 'corista', 'corista-logo-dark.svg'), 'utf8').replace(/<rect width="100%" height="100%"[^>]*\/>/, '').replace(/ width="\d+" height="\d+"/, ' class="logo"');
    const css = fs.readFileSync(path.join(D, 'manuale.css'), 'utf8');
    for (const [src, out, word] of [['manual-en.html', 'FCP-CORISTA_Manual.pdf', 'Manual'], ['manuale-it.html', 'FCP-CORISTA_Manuale.pdf', 'Manuale'],
                                    ['quick-guide-en.html', 'FCP-CORISTA_Quick-Guide.pdf', 'Quick guide'], ['guida-rapida-it.html', 'FCP-CORISTA_Guida-Rapida.pdf', 'Guida rapida']]) {
      const tmp = path.join(D, '_build.html');
      fs.writeFileSync(tmp, fs.readFileSync(path.join(D, src), 'utf8').replace('/*CSS*/', fonts + css).replace('<!--LOGO-->', logo));
      const w = new BrowserWindow({ show: false, width: 900, height: 1200 }); await w.loadFile(tmp); await new Promise(r => setTimeout(r, 2000));
      const pdf = await w.webContents.printToPDF({ pageSize: 'A4', printBackground: true, margins: { top: 0.55, bottom: 0.6, left: 0.6, right: 0.6 }, displayHeaderFooter: true, headerTemplate: '<div></div>',
        footerTemplate: `<div style="font:8px Arial;color:#888;width:100%;text-align:center">FCP · CORISTA ${VERSION} · ${word} · <span class="pageNumber"></span>/<span class="totalPages"></span></div>` });
      fs.writeFileSync(path.join(D, out), pdf); fs.rmSync(tmp, { force: true }); console.log('pdf', out, pdf.length); w.destroy();
    }
  } catch (e) { console.error('ERRORE', e); }
  app.quit();
});
