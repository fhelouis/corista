#!/bin/sh
# FCP CORISTA - installazione su Linux senza permessi di amministratore.
#   ./install.sh               app autonoma in ~/.local/share/fcp-corista, plugin VST3 in ~/.vst3
#   ./install.sh --uninstall   lo toglie
# Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
VST3="$HOME/.vst3"
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
APPDIR="$DATA/fcp-corista"
DESKTOP="$DATA/applications/fcp-corista.desktop"
if [ "${1:-}" = "--uninstall" ]; then
  rm -rf "$VST3/FCP CORISTA.vst3" "$APPDIR" "$DESKTOP"
  echo "FCP CORISTA removed / tolto."
  exit 0
fi
[ -d "$HERE/FCP CORISTA.vst3" ] || { echo "FCP CORISTA.vst3 not found next to install.sh"; exit 1; }
mkdir -p "$VST3"
rm -rf "$VST3/FCP CORISTA.vst3"
cp -R "$HERE/FCP CORISTA.vst3" "$VST3/"
rm -rf "$APPDIR"; mkdir -p "$APPDIR" "$DATA/applications"
cp -R "$HERE/app" "$APPDIR/"
cp "$HERE/corista.png" "$APPDIR/"
# la sandbox di Chromium vuole i "user namespace": dove sono chiusi l'app parte senza
FLAG=; unshare -Ur true 2>/dev/null || FLAG=--no-sandbox
cat > "$DESKTOP" <<EOD
[Desktop Entry]
Type=Application
Name=FCP CORISTA
Comment=Pitch editor
Exec="$APPDIR/app/fcp-corista" $FLAG %F
Icon=$APPDIR/corista.png
Categories=AudioVideo;Audio;
MimeType=audio/x-wav;audio/wav;audio/flac;audio/mpeg;
Terminal=false
EOD
chmod +x "$HERE"/*.AppImage 2>/dev/null || true
echo "FCP CORISTA installed / installato: app (menu) + $VST3/FCP CORISTA.vst3"
echo "Rescan the plug-ins in your DAW / Fai ripetere la ricerca dei plugin alla DAW."
echo "Email: start FCP Factory once and enter it there / avvia una volta FCP Factory e inserisci li' l'email."
