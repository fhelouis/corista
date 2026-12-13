#!/bin/zsh
# FCP CORISTA - setup Windows (.exe, NSIS) e archivio Linux (.tar.gz): app autonoma e plugin VST3.
# Ognuno contiene README, LEGGIMI e l'installer di FCP Factory (regola dell'ecosistema FCP).
#   prima: ZIG=/percorso/zig tools/cross-build.sh all, poi (in app/) electron-builder --win dir e --linux dir (vedi Makefile)
#   uso:   zsh installer/build-xplat.sh [win|linux|all]   ->  build/FCP-CORISTA-<v>-Windows-x64-setup.exe, build/FCP-CORISTA-<v>-Linux-x64.tar.gz
# Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
set -e
cd "${0:A:h}/.."
V=$(sed -n 's/.*kCoristaVersion = "\([^"]*\)".*/\1/p' plugin/core/CoristaCore.h | head -1); [[ -n $V ]] || { echo "versione non trovata"; exit 1; }
FD=../VIXER/FCP-FACTORY-app/dist
NSIS=${NSIS:-$HOME/Library/Caches/electron-builder/nsis/nsis-3.0.4.1}
python3 -I installer/readme-xplat.py >/dev/null
WHAT=${1:-all}
# --- Windows
if [[ $WHAT != linux ]]; then
W="build/win-x64/FCP CORISTA.vst3"; FW=$FD/FCP-Factory-win-setup.exe
AW=app/dist/win-unpacked
for f in "$W" "$FW" "$AW/resources/coristad.exe" app/build/icon.ico; do [[ -e $f ]] || { echo "manca $f"; exit 1; }; done
T=$(mktemp -d "${TMPDIR:-/tmp}/hwin.XXXX")
cp -R "$W" "$T/"; cp -R "$AW" "$T/app"; cp app/build/icon.ico "$T/corista.ico"; cp installer/win/*.txt "$T/"; cp LICENSE.txt "$T/"; cp "$FW" "$T/"
OUTW=$PWD/build/FCP-CORISTA-$V-Windows-x64-setup.exe
rm -f "$OUTW"
NSISDIR="$NSIS" "$NSIS/mac/makensis" -V2 -DVERSION=$V -DSRC="$T" -DOUT="$OUTW" installer/win/corista-setup.nsi
rm -rf "$T"
echo "OK $OUTW ($(du -h "$OUTW" | cut -f1)) — non firmato (Beta)"
fi
# --- Linux
if [[ $WHAT != win ]]; then
L="build/linux-x64/FCP CORISTA.vst3"; FL=$FD/FCP-Factory-linux-x86_64.AppImage
AL=app/dist/linux-unpacked
for f in "$L" "$FL" "$AL/resources/coristad"; do [[ -e $f ]] || { echo "manca $f"; exit 1; }; done
N=FCP-CORISTA-$V-Linux-x64
T=$(mktemp -d "${TMPDIR:-/tmp}/hlin.XXXX"); mkdir "$T/$N"
cp -R "$L" "$T/$N/"; cp -R "$AL" "$T/$N/app"; cp app/build/icon.png "$T/$N/corista.png"; cp installer/linux/install.sh installer/linux/*.txt LICENSE.txt "$T/$N/"; cp "$FL" "$T/$N/"
chmod 755 "$T/$N/"*.AppImage "$T/$N/install.sh"
rm -f "build/$N.tar.gz"
COPYFILE_DISABLE=1 tar --uid 0 --gid 0 --uname root --gname root -czf "build/$N.tar.gz" -C "$T" "$N"
rm -rf "$T"
echo "OK build/$N.tar.gz ($(du -h "build/$N.tar.gz" | cut -f1))"
fi
