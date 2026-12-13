#!/bin/bash
# FCP CORISTA · installer .pkg NON firmato con un certificato Apple (manca l'account sviluppatore): aprirlo con clic destro > Apri.
# Contiene l'app autonoma (/Applications), il plugin AU (/Library/Audio/Plug-Ins/Components), il plugin VST3 (/Library/Audio/Plug-Ins/VST3) e FCP Factory
# (come in tutti gli installer FCP, solo quella del Mac giusto). Leggimi IT/EN dentro l'installer e LEGGIMI.txt accanto.
# uso (dalla cartella CORISTA):  make pkg (fa prima plugin e app)   ->  build/FCP-CORISTA-<versione>-AppleSilicon.pkg e -Intel.pkg
#   installer/build-pkg.sh <versione> [arm64|x86_64|universal]
# Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
VERSION="${1:-1.0.2}"
ARCH="${2:-}"
if [ -z "$ARCH" ]; then "$0" "$VERSION" arm64; "$0" "$VERSION" x86_64; exit 0; fi
case "$ARCH" in arm64) SUFFIX=-AppleSilicon; FARCH=arm64;; x86_64) SUFFIX=-Intel; FARCH=x64;; universal) SUFFIX=; FARCH=;; *) echo "architettura sconosciuta: $ARCH"; exit 1;; esac
B=build/pkg$SUFFIX
rm -rf "$B"; mkdir -p "$B/root/Library/Audio/Plug-Ins/Components" "$B/root/Library/Audio/Plug-Ins/VST3" "$B/root/Applications" "$B/scripts" "$B/res"
cp -R "build/plugins/FCP CORISTA.component" "$B/root/Library/Audio/Plug-Ins/Components/"
cp -R "build/plugins/FCP CORISTA.vst3" "$B/root/Library/Audio/Plug-Ins/VST3/"
APP="app/dist/mac-universal/FCP CORISTA.app"
[ -d "$APP" ] || { echo "manca $APP (make app)"; exit 1; }
ditto "$APP" "$B/root/Applications/FCP CORISTA.app"
if [ "$ARCH" != universal ]; then
  while IFS= read -r -d '' f; do
    a=$(lipo -archs "$f" 2>/dev/null || true)
    case "$a" in *" "*) lipo -thin "$ARCH" "$f" -output "$f.thin" && mv "$f.thin" "$f";; esac
  done < <(find "$B/root" -type f -print0)
fi
for X in "$B/root/Library/Audio/Plug-Ins/Components/FCP CORISTA.component" "$B/root/Library/Audio/Plug-Ins/VST3/FCP CORISTA.vst3" "$B/root/Applications/FCP CORISTA.app"; do
  codesign --force --deep --sign - --timestamp=none "$X" >/dev/null 2>&1
  codesign --verify --deep --strict "$X"
done
cat > "$B/scripts/postinstall" <<'EOS'
#!/bin/bash
# le DAW rileggono l'elenco delle Audio Unit
/usr/bin/killall -9 AudioComponentRegistrar 2>/dev/null || true
exit 0
EOS
chmod +x "$B/scripts/postinstall"
pkgbuild --analyze --root "$B/root" "$B/components.plist" >/dev/null
python3 -I -c 'import plistlib,sys
p=sys.argv[1]; d=plistlib.load(open(p,"rb"))
for c in d: c["BundleIsRelocatable"]=False; c["BundleOverwriteAction"]="upgrade"
plistlib.dump(d,open(p,"wb"))' "$B/components.plist"
pkgbuild --root "$B/root" --component-plist "$B/components.plist" --scripts "$B/scripts" \
  --identifier it.felicianochiriaco.corista.pkg --version "$VERSION" --install-location / "$B/core.pkg"
source "../VIXER/FCP-FACTORY-app/scripts/pkg-factory.sh" "$B" "$FARCH"
case "$ARCH" in arm64) HOSTS=arm64;; x86_64) HOSTS=x86_64;; *) HOSTS=arm64,x86_64;; esac
cp installer/benvenuto.html installer/leggimi.html "$B/res/"
cat > "$B/distribution.xml" <<EOX
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>FCP CORISTA $VERSION</title>
  <organization>it.felicianochiriaco</organization>
  <welcome file="benvenuto.html" mime-type="text/html"/>
  <readme file="leggimi.html" mime-type="text/html"/>
  <options customize="never" require-scripts="true" hostArchitectures="$HOSTS"/>
  <volume-check><allowed-os-versions><os-version min="11.0"/></allowed-os-versions></volume-check>
  $FACTORY_DIST_SCRIPT
  <choices-outline><line choice="core"/>$FACTORY_DIST_OUTLINE</choices-outline>
  <choice id="core" title="FCP CORISTA"><pkg-ref id="it.felicianochiriaco.corista.pkg"/></choice>
  <pkg-ref id="it.felicianochiriaco.corista.pkg" version="$VERSION" onConclusion="none">core.pkg</pkg-ref>
  $FACTORY_DIST_CHOICES
</installer-gui-script>
EOX
OUT="build/FCP-CORISTA-$VERSION$SUFFIX.pkg"
productbuild --distribution "$B/distribution.xml" --resources "$B/res" --package-path "$B" "$OUT"
echo "creato: $OUT ($(du -h "$OUT" | cut -f1)) — NON firmato/notarizzato: aprire con clic destro > Apri"
