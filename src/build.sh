#!/bin/sh
# Builds DiscScope.exe on Linux with mingw-w64. Extra arguments go to the compiler.
set -e
[ -f font.h ] || python3 makeassets.py
X=x86_64-w64-mingw32
OUT=${OUT:-../DiscScope.exe}
O=$(mktemp -d)
$X-windres app.rc -O coff -o $O/app.o &
[ -f vorbis.o ] || $X-gcc -O2 -w -c stb_vorbis.c -o vorbis.o &
$X-g++ -std=c++17 -O2 -Wall -Wno-missing-field-initializers -Wno-unused-function -municode "$@" -c main.cpp -o $O/main.o
wait
$X-g++ -municode -mwindows -static -s $O/main.o $O/app.o vorbis.o -o "$OUT" -lole32 -loleaut32 -lshell32 -lshlwapi -lcomdlg32 -lgdi32 -lwinmm -lmfuuid -luuid
rm -r $O
