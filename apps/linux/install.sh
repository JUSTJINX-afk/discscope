#!/bin/sh
# Adds DiscScope to your apps menu, for your account only. "./install.sh remove" takes it out again.
# You can also skip this and just run ./discscope.
set -e
cd "$(dirname "$0")"
ID=io.github.justjinx_afk.discscope; DATA=${XDG_DATA_HOME:-$HOME/.local/share}; BIN=$HOME/.local/bin
if [ "$1" = remove ]; then
    rm -f "$BIN/discscope" "$DATA/applications/$ID.desktop" "$DATA/icons/hicolor/256x256/apps/$ID.png"
    echo "DiscScope is removed."; exit
fi
mkdir -p "$BIN" "$DATA/applications" "$DATA/icons/hicolor/256x256/apps"
cp discscope "$BIN/discscope.new"; chmod 755 "$BIN/discscope.new"; mv "$BIN/discscope.new" "$BIN/discscope"
sed "s|^Exec=.*|Exec=\"$BIN/discscope\" %F|" $ID.desktop > "$DATA/applications/$ID.desktop"
cp $ID.png "$DATA/icons/hicolor/256x256/apps/"
echo "DiscScope is in your apps menu now."
