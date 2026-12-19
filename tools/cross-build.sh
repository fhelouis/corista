#!/bin/zsh
# FCP CORISTA - plugin VST3 per Windows e Linux (x86_64) da questo Mac, con Zig (compilatore C/C++ con le librerie
# di sistema di Windows/MinGW e glibc; licenza MIT), come tools/cross-build.sh di FCP PRECISION. Il Mac usa il Makefile.
#
#   ZIG=/percorso/zig tools/cross-build.sh [win|linux|all]      (predefinito: all)
#
# Esce in build/win-x64 e build/linux-x64:
#   FCP CORISTA.vst3     plugin VST3 (Windows con la finestra HTML in WebView2; Linux con i controlli generici della DAW,
#                      l'email arriva da FCP Factory o FCP PRECISION)
#   coristad(.exe)       servizio dell'app autonoma (l'app Electron si fa poi: vedi installer/build-xplat.sh)
#   corista(.exe)        riga di comando; corista_test, accordi_test, live_test: prove del motore (da lanciare sul sistema giusto)
# Codice per CPU x86-64-v2 (SSE4.2, tutti i PC dal 2009 circa).
# Copyright (C) 2026 Feliciano Chiriaco - AGPL-3.0-only
set -euo pipefail
setopt NO_BG_NICE
cd "${0:A:h}/.."
ROOT=$PWD
ZIG=${ZIG:-$PWD/../_STRUMENTI/zig-0.13.0/zig}; [[ -x $ZIG ]] || ZIG=zig   # Zig resta in _STRUMENTI (13/12/2026)
command -v "$ZIG" >/dev/null || { echo "Zig non trovato: ZIG=/percorso/zig tools/cross-build.sh"; exit 1; }
export ZIG_GLOBAL_CACHE_DIR=${ZIG_GLOBAL_CACHE_DIR:-${TMPDIR:-/tmp}/zig-cache} ZIG_LOCAL_CACHE_DIR=${ZIG_LOCAL_CACHE_DIR:-${TMPDIR:-/tmp}/zig-cache}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}
WHAT=${1:-all}
VERSION=$(sed -n 's/.*kCoristaVersion = "\([^"]*\)".*/\1/p' plugin/core/CoristaCore.h | head -1)
[[ -n $VERSION ]] || { echo "versione non trovata"; exit 1; }

VST3SDK=../PRECISION/third_party/vst3sdk
WEBVIEW2=../PRECISION/third_party/webview2
SDK_COMMON=(
  base/source/baseiids.cpp base/source/fbuffer.cpp base/source/fdebug.cpp base/source/fobject.cpp
  base/source/fstreamer.cpp base/source/fstring.cpp base/source/timer.cpp base/source/updatehandler.cpp
  base/thread/source/flock.cpp pluginterfaces/base/conststringtable.cpp pluginterfaces/base/coreiids.cpp
  pluginterfaces/base/funknown.cpp pluginterfaces/base/ustring.cpp public.sdk/source/common/commoniids.cpp
  public.sdk/source/common/pluginview.cpp public.sdk/source/common/commonstringconvert.cpp
  public.sdk/source/main/pluginfactory.cpp public.sdk/source/main/moduleinit.cpp
  public.sdk/source/vst/vstsinglecomponenteffect.cpp public.sdk/source/vst/vstcomponentbase.cpp
  public.sdk/source/vst/vstbus.cpp public.sdk/source/vst/vstparameters.cpp public.sdk/source/vst/vstinitiids.cpp
  public.sdk/source/vst/utility/stringconvert.cpp
)
[[ -f $VST3SDK/pluginterfaces/base/funknownimpl.cpp ]] && SDK_COMMON+=(pluginterfaces/base/funknownimpl.cpp)
UI_FILES=(ui/index.html ui/style.css ui/guide.js ui/app.js ui/about.js ui/editor.js ui/mock.js ui/symbol.svg)

# compila in parallelo (JOBS alla volta): righe "sorgente<TAB>oggetto<TAB>opzioni"; si ferma al primo errore
compile_one() {
  local src=$1 obj=$2 opts=$3
  mkdir -p "${obj:h}"
  [[ -f $obj && ! $src -nt $obj && -z ${FORCE:-} ]] && return 0
  echo "  cc ${src#$ROOT/}"
  "$ZIG" c++ ${=opts} -c "$src" -o "$obj"
}
compile_all() {
  local list=$1 src obj opts fail=0 pid
  local -a pids
  while IFS=$'\t' read -r src obj opts; do
    compile_one "$src" "$obj" "$opts" &
    pids+=($!)
    if (( ${#pids} >= JOBS )); then
      wait ${pids[1]} || fail=1
      shift pids
    fi
  done < "$list"
  for pid in $pids; do wait $pid || fail=1; done
  (( fail == 0 )) || { echo "ERRORE di compilazione"; exit 1; }
}

build_one() {
  local plat=$1 target os ext vstdir sdkmain
  case $plat in
    win)   target=x86_64-windows-gnu;    os=win;   ext=.exe; vstdir=x86_64-win;   sdkmain=public.sdk/source/main/dllmain.cpp ;;
    linux) target=x86_64-linux-gnu.2.28; os=linux; ext=;     vstdir=x86_64-linux; sdkmain=public.sdk/source/main/linuxmain.cpp ;;
  esac
  local OUT=build/$os-x64 OBJ=build/$os-x64/obj
  mkdir -p "$OBJ"
  echo "== $os-x64 ($target)"
  local base="-target $target -mcpu=x86_64_v2 -std=c++17 -O3 -DNDEBUG -Iengine/include -Itests"
  [[ $os == win ]] && base+=" -D_USE_MATH_DEFINES -D_WIN32_WINNT=0x0A00 -DUNICODE -D_UNICODE" || base+=" -fPIC -pthread"
  local warn="-Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations"
  local list=$OBJ/list.txt; : > "$list"
  local f
  for f in engine/src/*.cpp; do printf '%s\t%s\t%s\n' "$ROOT/$f" "$ROOT/$OBJ/engine/${f:t:r}.o" "$base $warn" >> "$list"; done
  # plugin: nucleo, rete, finestra (Windows), VST3 e SDK di Steinberg (licenza MIT)
  local pl="$base -fvisibility=hidden -I$VST3SDK -I$WEBVIEW2/include -DRELEASE=1"
  for f in plugin/core/CoristaCore.cpp plugin/core/Account.cpp plugin/core/ProjectDir.cpp plugin/core/NetWin.cpp plugin/core/NetCurl.cpp; do
    printf '%s\t%s\t%s\n' "$ROOT/$f" "$ROOT/$OBJ/plugin/${f:t:r}.o" "$pl $warn" >> "$list"; done
  [[ $os == win ]] && printf '%s\t%s\t%s\n' "$ROOT/plugin/ui/WebEditorWin.cpp" "$ROOT/$OBJ/plugin/WebEditorWin.o" "$pl $warn" >> "$list"
  printf '%s\t%s\t%s\n' "$ROOT/plugin/vst3/CoristaVST3.cpp" "$ROOT/$OBJ/plugin/CoristaVST3.o" "$pl -w" >> "$list"
  for f in "${SDK_COMMON[@]}" $sdkmain; do
    printf '%s\t%s\t%s\n' "$ROOT/$VST3SDK/$f" "$ROOT/$OBJ/sdk/${f//\//_}.o" "$pl -w" >> "$list"; done
  for f in tools/corista.cpp tests/corista_test.cpp tests/accordi_test.cpp tests/live_test.cpp; do
    printf '%s\t%s\t%s\n' "$ROOT/$f" "$ROOT/$OBJ/tools/${f:t:r}.o" "$base $warn" >> "$list"; done
  printf '%s\t%s\t%s\n' "$ROOT/tools/coristad.cpp" "$ROOT/$OBJ/app/coristad.o" "$base -I../PRECISION/third_party/miniaudio -w" >> "$list"
  compile_all "$list"

  local eng=($OBJ/engine/*.o)
  local syslibs
  if [[ $os == win ]]; then syslibs=(-lole32 -luuid); else syslibs=(-ldl -lpthread -lm); fi
  local ld=(-target $target -O2 -s)
  [[ $os == linux ]] && ld+=(-pthread)
  echo "  ld corista$ext e prove del motore"
  "$ZIG" c++ $ld -o "$OUT/corista$ext" $OBJ/tools/corista.o $eng $syslibs
  for f in corista_test accordi_test live_test; do "$ZIG" c++ $ld -o "$OUT/$f$ext" $OBJ/tools/$f.o $eng $syslibs; done

  # servizio dell'app autonoma: stesso nucleo del plugin, uscita audio con miniaudio
  echo "  ld coristad$ext"
  local core=($OBJ/plugin/CoristaCore.o $OBJ/plugin/Account.o $OBJ/plugin/ProjectDir.o $OBJ/plugin/NetWin.o $OBJ/plugin/NetCurl.o)
  if [[ $os == win ]]; then "$ZIG" c++ $ld -static -o "$OUT/coristad$ext" $OBJ/app/coristad.o $core $eng -lole32 -luuid -lwinhttp -lshell32 -lwinmm
  else "$ZIG" c++ $ld -o "$OUT/coristad" $OBJ/app/coristad.o $core $eng -ldl -lpthread -lm; fi

  # bundle VST3: Contents/<architettura>/FCP CORISTA.(vst3|so) e Contents/Resources con interfaccia e licenze
  local B="$OUT/FCP CORISTA.vst3" bin
  rm -rf "$B"; mkdir -p "$B/Contents/$vstdir" "$B/Contents/Resources/ui"
  local plo=($OBJ/plugin/*.o $OBJ/sdk/*.o)
  if [[ $os == win ]]; then
    bin="$B/Contents/$vstdir/FCP CORISTA.vst3"
    "$ZIG" c++ $ld -shared -o "$bin" $plo $eng -lole32 -luuid -lwinhttp -lshell32 -luser32 -lgdi32 -lversion
    rm -f "$B/Contents/$vstdir/"*.lib "$OUT/"*.lib 2>/dev/null || true
    cp $WEBVIEW2/x64/WebView2Loader.dll "$B/Contents/Resources/"
    cp $WEBVIEW2/LICENSE.txt "$B/Contents/Resources/LICENSE-WEBVIEW2.txt"
  else
    bin="$B/Contents/$vstdir/FCP CORISTA.so"
    "$ZIG" c++ $ld -shared -o "$bin" $plo $eng -ldl -lpthread -lm -Wl,--version-script=plugin/vst3/linux-exports.map
  fi
  cp $UI_FILES "$B/Contents/Resources/ui/"
  cp $VST3SDK/LICENSE.txt "$B/Contents/Resources/LICENSE-VST3SDK.txt"
  cp LICENSE.txt "$B/Contents/Resources/LICENSE.txt"
  echo "  OK $OUT ($VERSION)"
  ls -la "$OUT" | grep -v obj
}

case $WHAT in
  win) build_one win ;;
  linux) build_one linux ;;
  all) build_one win; build_one linux ;;
  *) echo "uso: tools/cross-build.sh [win|linux|all]"; exit 1 ;;
esac
