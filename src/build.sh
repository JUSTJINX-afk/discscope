#!/bin/sh
# Builds DiscScope.exe on Linux with mingw-w64. Extra arguments go to the compiler.
set -e
[ -f font.h ] || python3 makeassets.py
X=x86_64-w64-mingw32
OUT=${OUT:-../DiscScope.exe}
O=$(mktemp -d)
# The version number is the first line of ../version.txt
V=$(head -n 1 ../version.txt | tr -d ' \r')
N=$(echo "$V.0.0.0" | cut -d. -f1-4 | tr . ,)
printf '#define VERSION "%s"\n#define VERSION_W L"%s"\n#define VERSION_NUM %s\n' "$V" "$V" "$N" > $O/version.h
$X-windres -I $O app.rc -O coff -o $O/app.o &
[ -f vorbis.o ] || $X-gcc -O2 -w -c stb_vorbis.c -o vorbis.o &
$X-g++ -std=c++17 -O2 -Wall -Wno-missing-field-initializers -Wno-unused-function -municode -I$O "$@" -c main.cpp -o $O/main.o
wait
$X-g++ -municode -mwindows -static -s $O/main.o $O/app.o vorbis.o -o "$OUT" -lole32 -loleaut32 -lshell32 -lshlwapi -lcomdlg32 -lgdi32 -lwinmm -lwinhttp -lmfuuid -luuid
rm -r $O
