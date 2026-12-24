#!/bin/bash
# Builds DiscScope for 32-bit iPhones, iPads and iPods (iOS 6 to 10) on Ubuntu 24.04. New versions of Xcode can't.
#   apt install clang-18 llvm-18 libc++-18-dev python3 git curl bzip2 zip libplist-dev
#   apps/oldphone/build.sh <folder for downloads> <file.ipa>
set -e
HERE=$(cd "$(dirname "$0")" && pwd); SRC=$HERE/../../src; OUT=$(realpath -m "$2"); mkdir -p "$1"; cd "$1"; T=$PWD
# ------------------------------------------------ tools and Apple's list of system functions
if [ ! -e ready ]; then
    rm -rf ld sdks llvm cxx; mkdir ld cxx
    for f in ld64_osx-64-530-h22e3a40_23 tapi-1100.0.11-h1bb5118_0 libllvm12-12.0.1-hf817b99_2 libuuid-2.32.1-h7f98852_1000; do curl -fsSL https://conda.anaconda.org/conda-forge/linux-64/$f.tar.bz2 | tar xj -C ld; done
    git clone -q --depth 1 --filter=blob:none --sparse https://github.com/theos/sdks sdks; git -C sdks sparse-checkout set iPhoneOS9.3.sdk
    git clone -q --depth 1 --filter=blob:none --sparse -b llvmorg-18.1.3 https://github.com/llvm/llvm-project llvm 2>/dev/null; git -C llvm sparse-checkout set libcxx/src libcxxabi/src libcxxabi/include
    [ -x ldid ] || { curl -fsSL -o ldid https://github.com/ProcursusTeam/ldid/releases/download/v2.1.5-procursus7/ldid_linux_x86_64; chmod +x ldid; }
    L=sdks/iPhoneOS9.3.sdk/usr/lib/system       # two gaps in that list
    printf -- '---\narchs: [ armv7 ]\nplatform: ios\ninstall-name: /usr/lib/system/liblaunch.dylib\nexports:\n  - archs: [ armv7 ]\n    symbols: [ ]\n...\n' > $L/liblaunch.tbd
    sed -i '0,/symbols:            \[ /s//&_memset, _memcpy, _memmove, _memcmp, _memchr, _bzero, _strcmp, _strchr, _strncmp, /' $L/libsystem_platform.tbd
fi
F="-target armv7-apple-ios6.0 -isysroot $T/sdks/iPhoneOS9.3.sdk -fvisibility=hidden -w"; X="$F -nostdinc++ -isystem /usr/lib/llvm-18/include/c++/v1 -D_LIBCPP_DISABLE_AVAILABILITY -fno-exceptions -fno-objc-exceptions"
# The C++ library goes inside the app, because the one in iOS 6 is too old.
if [ ! -e ready ]; then
    for f in libcxx/src/{algorithm,error_category,hash,random,string,system_error,vector,stdexcept,verbose_abort} libcxxabi/src/{cxa_guard,cxa_virtual,private_typeinfo,stdlib_exception,stdlib_stdexcept,stdlib_typeinfo,abort_message}; do echo $f; done |
        xargs -P 8 -I{} sh -c "clang++-18 $X -std=c++20 -Os -D_LIBCPP_BUILDING_LIBRARY -DLIBCXX_BUILDING_LIBCXXABI -D_LIBCXXABI_BUILDING_LIBRARY -D_LIBCXXABI_NO_EXCEPTIONS -Illvm/libcxx/src -Illvm/libcxxabi/include -Illvm/libcxxabi/src -c llvm/{}.cpp -o cxx/\$(echo {} | tr / _).o"
    llvm-ar-18 rcs cxx/lib.a cxx/*.o; touch ready
fi
# ------------------------------------------------ the app
V=$(head -1 "$HERE/../../version.txt" | tr -d '\r\n '); rm -rf b Payload; mkdir b; printf '#define VERSION "%s"\n#define VERSION_W L"%s"\n' $V $V > b/version.h
O="-O3 -DOLD_PHONE -Ib -I$SRC"
for f in old apple; do clang++-18 $X $O -std=c++17 -fobjc-arc -c "$SRC/$f.mm" -o b/$f.o & done; clang++-18 $X $O -std=c++17 -c "$HERE/new.cpp" -o b/new.o & clang-18 $F $O -c "$SRC/sound.c" -o b/sound.o; wait
A=Payload/DiscScope.app; mkdir -p $A; echo _main > b/keep
# Flat namespace: the phone looks for each function in every library, since Apple moved some around between iOS versions.
LD_LIBRARY_PATH=$T/ld/lib clang++-18 $F -fuse-ld=$T/ld/bin/x86_64-apple-darwin13.4.0-ld -mlinker-version=530 -nostdlib++ -Wl,-flat_namespace -dead_strip -Wl,-exported_symbols_list,b/keep -Wl,-pie b/*.o cxx/lib.a \
    $(for f in UIKit Foundation CoreFoundation QuartzCore OpenGLES AudioToolbox AVFoundation CoreMedia MediaPlayer CoreText CoreGraphics; do echo -framework $f; done) -o $A/DiscScope 2> b/log || { grep -v "building for iOS" b/log; exit 1; }
llvm-strip-18 -x $A/DiscScope
sed "s/VERSION/$V/" "$HERE/Info.plist" > $A/Info.plist; printf 'APPL????' > $A/PkgInfo; cp "$HERE"/icons/*.png $A/; ./ldid -S $A/DiscScope
rm -f "$OUT"; zip -qr -X "$OUT" Payload; ls -l "$OUT"
