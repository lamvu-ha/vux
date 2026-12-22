#!/bin/bash
# Makes ra/MacUI.exe and ra/MacUI-khong-hinh-nen.exe
cd "$(dirname "$0")"; CC=("/c/Program Files/Windhawk/Compiler/bin/clang++.exe" --target=x86_64-w64-mingw32)
printf '#include <stdint.h>\n#include <stddef.h>\nextern "C" __declspec(dllexport) uint64_t sum(const uint8_t*p,size_t n){uint64_t h=14695981039346656037ull;while(n--)h=(h^*p++)*1099511628211ull;return h;}' > sum.cpp
"${CC[@]}" -shared -static -O2 sum.cpp -o sum.dll &
"${CC[@]}" -static -mwindows -municode -std=c++20 -O2 -Wall -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 cai.cpp -o go.exe -lcabinet -lole32 -lshell32 -luuid -ladvapi32 -s || exit 1; wait
python -X utf8 bieu_tuong.py go.exe && python -X utf8 dong_goi.py
