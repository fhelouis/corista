// Firma ad-hoc dopo il pacchetto (electron-builder "afterPack"), come VIXER/FCP-VIXER-app/scripts/adhoc-sign.js,
// ma salta le cartelle "-temp" della build universale: firmarle prima dell'unione rende diversi i CodeResources
// delle due architetture e @electron/universal si ferma. Si firma solo l'app universale finale.
const { execFileSync } = require('child_process');
const path = require('path');
exports.default = async function (context) {
  if (context.electronPlatformName !== 'darwin' || /-temp$/.test(context.appOutDir)) return;
  const app = path.join(context.appOutDir, context.packager.appInfo.productFilename + '.app');
  execFileSync('codesign', ['--force', '--deep', '--sign', '-', '--timestamp=none', app], { stdio: 'inherit' });
  execFileSync('codesign', ['--verify', '--deep', '--strict', '--verbose=2', app], { stdio: 'inherit' });
  console.log('firma ad-hoc ok:', app);
};
