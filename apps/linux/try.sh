#!/bin/sh
# Usage: try.sh <folder with the packages> <picture.xwd>. Runs inside a fresh copy of a Linux system:
# installs DiscScope the normal way for that system, opens it on a pretend screen and takes a picture.
set -e
P=$1; . /etc/os-release
case "$ID $ID_LIKE" in
*debian*) export DEBIAN_FRONTEND=noninteractive; [ "$ID$VERSION_ID" != debian11 ] || sed -i /security/d /etc/apt/sources.list; apt-get update -qq; apt-get install -y -qq --allow-downgrades "$P/DiscScope-linux.deb" xvfb > /dev/null;;
*suse*) zypper -q --non-interactive --no-gpg-checks install --allow-unsigned-rpm "$P/DiscScope-linux.rpm" xorg-x11-server-Xvfb > /dev/null;;
*rhel*|*fedora*) dnf install -y -q "$P/DiscScope-linux.rpm" xorg-x11-server-Xvfb > /dev/null;;
*arch*) pacman -Syu --noconfirm --quiet xorg-server-xvfb libxcursor libxi libxrandr > /dev/null; tar -C /tmp -xzf "$P/DiscScope-linux.tar.gz"; HOME=/root /tmp/DiscScope/install.sh; PATH=$PATH:/root/.local/bin;;
esac
mkdir /tmp/screen; Xvfb :7 -screen 0 1280x1024x24 -fbdir /tmp/screen > /dev/null 2>&1 & sleep 2; export DISPLAY=:7
discscope > /tmp/log 2>&1 & D=$!; sleep 6
kill -0 $D || { cat /tmp/log; exit 1; }
cp /tmp/screen/Xvfb_screen0 "$2"
echo "$PRETTY_NAME: installed and running"
