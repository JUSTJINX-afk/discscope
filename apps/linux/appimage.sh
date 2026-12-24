#!/bin/sh
# Usage: appimage.sh <discscope program> <output.AppImage>. Needs appimagetool on the PATH.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
D=$(mktemp -d)/DiscScope.AppDir
mkdir -p "$D/usr/bin"
install -m 755 "$1" "$D/usr/bin/discscope"
cp "$HERE/discscope.desktop" "$HERE/discscope.png" "$D/"
ln -s discscope.png "$D/.DirIcon"
ln -s usr/bin/discscope "$D/AppRun"
ARCH=$(uname -m) appimagetool --no-appstream "$D" "$2"
