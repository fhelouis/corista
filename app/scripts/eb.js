// Lancia electron-builder usando Electron come Node (questo Mac non ha Node). Riusa le dipendenze di VIXER/FCP-VIXER-app.
// uso: "make app" nella cartella CORISTA
process.defaultApp = true;
require('../../../VIXER/FCP-VIXER-app/node_modules/electron-builder/cli.js');
