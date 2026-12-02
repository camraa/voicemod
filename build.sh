#!/bin/sh
# Compile Camra Voice pour Windows 64 bits depuis Linux ou WSL (MinGW-w64).
#   ./build.sh            -> out/Camra Voice.exe
#   ./build.sh test       -> + tests
#   ./build.sh installer  -> + out/Camra Voice Setup.exe (NSIS)
#   ./build.sh all        -> tout
# Paquets Debian/Ubuntu : g++-mingw-w64-x86-64-posix git nsis (et wine64 pour lancer les tests)
set -e
cd "$(dirname "$0")"
IMGUI_REV=d3b36a875f0f7e7446b99606ca3d6df27b7dad7a
CAMRA_UI_REV=b949327eca42649ec60c147a1c2f6c933d2ff566   # code commun (camraa/camra-ui)
CXX=${CXX:-x86_64-w64-mingw32-g++}
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
RNNOISE_REV=6cbfd53eb348a8d394e0757b4025c6ded34eb2b6
CC=${CC:-x86_64-w64-mingw32-gcc}
FLAGS="-O2 -std=c++20 -DUNICODE -D_UNICODE -DNDEBUG -Ithird_party/imgui -Ithird_party/imgui/backends -Ithird_party/camra-ui -Ithird_party/rnnoise/include -Isrc"
RN_SRC="denoise rnn rnn_data pitch kiss_fft celt_lpc rnn_reader"
LIBS="-ld3d11 -ldxgi -ld3dcompiler -lwinmm -ldwmapi -lgdi32 -luser32 -limm32 -lshell32 -ladvapi32 -lole32 -loleaut32 -lcomdlg32 -lmfuuid -luuid -lpropsys -lwinhttp -lversion -lbcrypt"

# Dear ImGui, version figée
if [ ! -f third_party/imgui/imgui.h ]; then
  echo "== Téléchargement de Dear ImGui ($IMGUI_REV)"
  rm -rf third_party/imgui && mkdir -p third_party/imgui
  git -C third_party/imgui init -q
  git -C third_party/imgui fetch -q --depth 1 https://github.com/ocornut/imgui.git $IMGUI_REV
  git -C third_party/imgui checkout -q FETCH_HEAD
fi

# Code commun (camraa/camra-ui : interface, mises à jour), version figée
if [ "$(cat third_party/camra-ui/.rev 2>/dev/null)" != "$CAMRA_UI_REV" ]; then
  echo "== Téléchargement de camra-ui ($CAMRA_UI_REV)"
  rm -rf third_party/camra-ui && mkdir -p third_party/camra-ui
  git -C third_party/camra-ui init -q
  git -C third_party/camra-ui fetch -q --depth 1 https://github.com/camraa/camra-ui.git $CAMRA_UI_REV
  git -C third_party/camra-ui checkout -q FETCH_HEAD
  echo "$CAMRA_UI_REV" > third_party/camra-ui/.rev
fi

# RNNoise (réduction de bruit, Xiph.Org / Mozilla, BSD), version figée
if [ ! -f third_party/rnnoise/include/rnnoise.h ]; then
  echo "== Téléchargement de RNNoise ($RNNOISE_REV)"
  rm -rf third_party/rnnoise && mkdir -p third_party/rnnoise
  git -C third_party/rnnoise init -q
  git -C third_party/rnnoise fetch -q --depth 1 https://github.com/xiph/rnnoise.git $RNNOISE_REV
  git -C third_party/rnnoise checkout -q FETCH_HEAD
fi

mkdir -p out obj
for f in $RN_SRC; do
  [ -f obj/rn_$f.o ] || $CC -O2 -Ithird_party/rnnoise/include -Ithird_party/rnnoise/src -c third_party/rnnoise/src/$f.c -o obj/rn_$f.o
done
for f in imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp backends/imgui_impl_win32.cpp backends/imgui_impl_dx11.cpp; do
  o=obj/$(basename $f .cpp).o
  [ -f $o ] || $CXX $FLAGS -c third_party/imgui/$f -o $o
done
$WINDRES -I src src/app.rc -O coff -o obj/app_res.o
$CXX $FLAGS -municode -mwindows -c src/main.cpp -o obj/main.o
$CXX -municode -mwindows -static -s obj/main.o obj/app_res.o obj/imgui*.o obj/rn_*.o -o "out/Camra Voice.exe" $LIBS
echo "== OK : out/Camra Voice.exe"

if [ "$1" = "test" ] || [ "$1" = "all" ]; then
  echo "== Tests des effets audio (natif)"
  mkdir -p obj/natif
  for f in $RN_SRC; do
    [ -f obj/natif/rn_$f.o ] || ${HOSTCC:-gcc} -O2 -Ithird_party/rnnoise/include -Ithird_party/rnnoise/src -c third_party/rnnoise/src/$f.c -o obj/natif/rn_$f.o
  done
  ${HOSTCXX:-g++} -O2 -std=c++20 -Ithird_party/rnnoise/include test/dsp_test.cpp obj/natif/rn_*.o -o out/dsp_test -lm && ./out/dsp_test
  echo "== Tests du mélangeur (sous Wine si disponible)"
  $CXX $FLAGS test/mixer_test.cpp obj/rn_*.o -o out/mixer_test.exe -static $LIBS
  WINE=$(command -v wine64 || command -v wine || true)
  if [ -n "$WINE" ] && [ -z "$NO_WINE" ]; then (cd out && "$WINE" mixer_test.exe); else echo "(Wine absent : lance out/mixer_test.exe sous Windows)"; fi
fi
if [ "$1" = "installer" ] || [ "$1" = "all" ]; then
  makensis -V2 -INPUTCHARSET UTF8 installer/CamraVoice.nsi
  echo "== OK : out/Camra Voice Setup.exe"
fi
