#!/bin/bash
# Builds wave.exe with Windhawk's clang; only what changed, side by side.
cd "$(dirname "$0")" && mkdir -p obj || exit 1
CC=("/c/Program Files/Windhawk/Compiler/bin/clang++.exe" --target=x86_64-w64-mingw32)
new() { for h in now.h desk.h tray.h menus.inc "$1.cpp"; do [ "$h" -nt "obj/$1.o" ] && return 0; done; return 1; }
P=()
for f in wave media overlay pills desk kinds bar tray mission switch apps rings live mirror screens twin hue hoc; do
  if new $f; then rm -f obj/$f.o; "${CC[@]}" -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -std=c++20 -O2 -Wall -c $f.cpp -o obj/$f.o & P+=($!); fi
done
for p in "${P[@]}"; do wait $p || F=1; done; [ -z "$F" ] || exit 1
"${CC[@]}" -static -mwindows obj/*.o -o wave.exe -ld3d11 -ldxgi -ld3dcompiler_47 -lwindowscodecs -ldwmapi -ldcomp -ld2d1 -ldwrite -lole32 -loleaut32 -lruntimeobject -luuid -lwbemuuid -lwinhttp -luiautomationcore -lwlanapi -liphlpapi -lpowrprof -lsecur32 -lversion -lnormaliz -lgdi32 -lwinmm -lshell32 -lshlwapi -ladvapi32 -s && python manifest.py wave.exe
