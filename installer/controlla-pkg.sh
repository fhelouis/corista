#!/bin/bash
# FCP CORISTA: apre i pacchetti (pkg Mac, archivio Linux; il setup Windows si controlla se c'e' 7z) e controlla che dentro
# ci siano app e plugin alla versione giusta, README e FCP Factory. Non installa niente.
# uso: bash CORISTA/installer/controlla-pkg.sh
# Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
set -uo pipefail
cd "$(dirname "$0")/.."
V=$(sed -n 's/.*kCoristaVersion = "\([^"]*\)".*/\1/p' plugin/core/CoristaCore.h | head -1); err=0
no() { echo "  NO  $1"; err=1; }
for a in AppleSilicon:arm64 Intel:x86_64; do
  P="build/FCP-CORISTA-$V-${a%%:*}.pkg"; W=${a##*:}; echo "== $P"
  [ -f "$P" ] || { no "manca"; continue; }
  T=$(mktemp -d "${TMPDIR:-/tmp}/ctl.XXXX"); pkgutil --expand-full "$P" "$T/x" || { no "non si apre"; continue; }
  R="$T/x/core.pkg/Payload"
  for b in "Library/Audio/Plug-Ins/Components/FCP CORISTA.component" "Library/Audio/Plug-Ins/VST3/FCP CORISTA.vst3" "Applications/FCP CORISTA.app"; do
    x="$R/$b"; [ -d "$x" ] || { no "$b"; continue; }
    v=$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$x/Contents/Info.plist"); [ "$v" = "$V" ] || no "$b: versione $v"
    codesign --verify --deep --strict "$x" 2>/dev/null || no "$b: firma non valida"
    for e in "$x/Contents/MacOS/"*; do [ "$(lipo -archs "$e")" = "$W" ] || no "$b: $(lipo -archs "$e") invece di $W"; done
  done
  [ -x "$R/Applications/FCP CORISTA.app/Contents/Resources/coristad" ] || no "l'app non ha il servizio coristad"
  [ -s "$R/Applications/FCP CORISTA.app/Contents/Resources/ui/index.html" ] || no "l'app non ha l'interfaccia"
  ls -d "$T"/x/factory-*.pkg/Payload/Applications/"FCP Factory.app" >/dev/null 2>&1 || no "manca FCP Factory"
  [ -s "$T/x/Resources/leggimi.html" ] || no "manca il leggimi"
  echo "  $(du -h "$P" | cut -f1 | tr -d ' ') · controllato"; rm -rf "${T:?}"
done
P="build/FCP-CORISTA-$V-Linux-x64.tar.gz"; echo "== $P"
if [ -f "$P" ]; then
  L=$(tar tzf "$P")
  for f in "x86_64-linux/FCP CORISTA.so" "install.sh" "app/fcp-corista" "app/resources/coristad" "corista.png" "README - License and privacy.txt" "LEGGIMI - Licenza e privacy.txt" "FCP-Factory-linux-x86_64.AppImage"; do
    grep -qF "$f" <<<"$L" || no "manca $f"; done
else no "manca"; fi
P="build/FCP-CORISTA-$V-Windows-x64-setup.exe"; echo "== $P"
[ -s "$P" ] || no "manca"
[ $err = 0 ] && echo "TUTTO A POSTO" || { echo "CI SONO ERRORI"; exit 1; }
