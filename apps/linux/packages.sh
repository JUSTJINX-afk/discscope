#!/bin/bash
# Usage: packages.sh <discscope program> <output folder>
# Makes the AppImage, .deb, .rpm, .flatpak and .tar.gz. Needs appimagetool, dpkg-deb, rpmbuild and flatpak.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); PROGRAM=$(realpath "$1"); mkdir -p "$2"; OUT=$(realpath "$2"); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
ID=io.github.justjinx_afk.discscope; V=$(head -n 1 "$HERE/../../version.txt" | tr -d ' \r'); URL=https://justjinx-afk.github.io/discscope/
ABOUT="CD and music player with retro visuals"

put() {     # put <folder>: the program, its menu entry and its icon, laid out the way Linux expects
    install -Dm755 "$PROGRAM" "$1/bin/discscope"
    install -Dm644 "$HERE/$ID.desktop" "$1/share/applications/$ID.desktop"
    install -Dm644 "$HERE/discscope.png" "$1/share/icons/hicolor/256x256/apps/$ID.png"
}

# AppImage: one file, no install
A=$T/DiscScope.AppDir; put "$A/usr"; cp "$HERE/$ID.desktop" "$A/"; cp "$HERE/discscope.png" "$A/$ID.png"; ln -s $ID.png "$A/.DirIcon"; ln -s usr/bin/discscope "$A/AppRun"
ARCH=x86_64 appimagetool --no-appstream "$A" "$OUT/DiscScope-linux.AppImage"

# .deb: Debian, Ubuntu, Mint, Pop!_OS
D=$T/deb; put "$D/usr"; mkdir "$D/DEBIAN"
cat > "$D/DEBIAN/control" <<EOF
Package: discscope
Version: $V
Architecture: amd64
Maintainer: JUSTJINX-afk <JUSTJINX-afk@users.noreply.github.com>
Section: sound
Priority: optional
Homepage: $URL
Installed-Size: $(du -sk "$D/usr" | cut -f1)
Depends: libc6 (>= 2.31), libx11-6, libxext6
Recommends: libxcursor1, libxi6, libxrandr2, libxfixes3, libxss1, libgl1, libcurl4 | libcurl4t64 | wget
Description: $ABOUT
 Plays audio CDs and your own songs, with 24 visual patterns
 in chunky 1990s console graphics.
EOF
dpkg-deb --root-owner-group -Zxz -b "$D" "$OUT/DiscScope-linux.deb"

# .rpm: Fedora, Red Hat, Rocky, openSUSE
put "$T/rpm/usr"
cat > "$T/discscope.spec" <<EOF
Name: discscope
Version: $V
Release: 1
Summary: $ABOUT
License: Freeware
URL: $URL
Requires: libX11.so.6()(64bit), libXext.so.6()(64bit)
Recommends: libXcursor.so.1()(64bit), libXi.so.6()(64bit), libXrandr.so.2()(64bit), libcurl.so.4()(64bit)
%global debug_package %{nil}
%global __os_install_post %{nil}
%global _build_id_links none
%description
Plays audio CDs and your own songs, with 24 visual patterns in chunky 1990s console graphics.
%install
cp -a $T/rpm/. %{buildroot}/
%files
/usr/bin/discscope
/usr/share/applications/$ID.desktop
/usr/share/icons/hicolor/256x256/apps/$ID.png
EOF
rpmbuild -bb --quiet --target x86_64 --define "_topdir $T/rpmbuild" --define "_binary_payload w9.gzdio" "$T/discscope.spec"
cp "$T"/rpmbuild/RPMS/x86_64/*.rpm "$OUT/DiscScope-linux.rpm"

# .tar.gz: everything else, such as Arch
G=$T/DiscScope; mkdir "$G"; cp "$PROGRAM" "$G/discscope"; cp "$HERE/$ID.desktop" "$HERE/install.sh" "$G/"; cp "$HERE/discscope.png" "$G/$ID.png"; chmod 755 "$G/discscope" "$G/install.sh"
tar -C "$T" --owner=0 --group=0 -czf "$OUT/DiscScope-linux.tar.gz" DiscScope

# .flatpak: any system with Flatpak, including the ones where nothing else runs
if command -v flatpak > /dev/null; then
    F=$T/flatpak; put "$F/files"; mkdir "$F/var"
    printf '[Application]\nname=%s\nruntime=org.freedesktop.Platform/x86_64/25.08\nsdk=org.freedesktop.Sdk/x86_64/25.08\n' $ID > "$F/metadata"      # same as "flatpak build-init", without downloading the toolkit
    flatpak build-finish "$F" --command=discscope --share=network --share=ipc --socket=wayland --socket=fallback-x11 --socket=pulseaudio --device=all --filesystem=xdg-music:ro --filesystem=/run/media:ro --filesystem=/media:ro
    flatpak build-export "$T/repo" "$F"
    flatpak build-bundle --runtime-repo=https://flathub.org/repo/flathub.flatpakrepo "$T/repo" "$OUT/DiscScope-linux.flatpak" $ID
fi
ls -l "$OUT"
