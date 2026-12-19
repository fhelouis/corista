// FCP CORISTA · app autonoma · ponte verso il processo principale. window.corista e' lo stesso ponte che la finestra del
// plugin mette nella pagina (plugin/ui/WebEditor.mm), cosi' l'interfaccia in ../ui e' la stessa; window.coristaApp e' quello
// che solo l'app ha (file, trasporto). Niente Node nella pagina.
// Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
const { contextBridge, ipcRenderer, webUtils } = require('electron');
const call = (name, ...a) => ipcRenderer.invoke(name, ...a);

contextBridge.exposeInMainWorld('corista', {
  plugin: true,
  app: true,
  send: cmd => call('co-send', cmd),
  info: () => call('co-version').then(v => ({ plugin: true, version: v })),
  messagesText: () => call('co-messages'),
  onEvent: fn => { ipcRenderer.on('co-event', (e, ev) => fn(ev)); call('co-send', { type: 'ready' }); },
  store: name => call('co-store-get', name),
  storeSet: (name, text) => call('co-store-set', name, text),
  licensePost: body => call('co-license', body),
  keys: () => {},
  openUrl: u => call('co-open-url', u),
  nagState: () => call('co-nag-state'),
  nagDone: () => call('co-nag-done'),
  account: () => call('co-account'),
  setAccount: (email, lang) => call('co-set-account', email, lang)
});
contextBridge.exposeInMainWorld('coristaApp', {
  mac: process.platform === 'darwin',
  onApp: fn => ipcRenderer.on('co-app', (e, ev) => fn(ev)),
  doc: () => call('co-doc'),
  open: () => call('co-open'),
  openPath: p => call('co-open-path', p),
  pathForFile: f => { try { return webUtils.getPathForFile(f); } catch (e) { return ''; } },
  save: () => call('co-save'),
  saveAs: () => call('co-save-as'),
  exportMenu: () => call('co-export-menu'),
  exportAs: kind => call('co-export', kind),
  transport: cmd => call('co-transport', cmd)
});
