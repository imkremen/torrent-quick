#!/bin/bash
# Makes dist/torrent-quick.dmg of an existing build. Signed only for this computer: others have to allow it by hand.
set -euo pipefail
cd "$(dirname "$0")/.."
rm -rf dist/macos
mkdir -p dist/macos
cp -R build/torrent-quick.app dist/macos/Torrents.app
"$(qtpaths6 --query QT_INSTALL_BINS 2>/dev/null || dirname "$(command -v macdeployqt)")/macdeployqt" dist/macos/Torrents.app -qmldir=qml

# macdeployqt also brings plugins nobody asked for, some without the libraries they need.
contents=dist/macos/Torrents.app/Contents
again=yes
while [ -n "$again" ]; do
    again=
    while IFS= read -r plugin; do
        for library in $(otool -L "$plugin" | sed -n 's|^[[:space:]]*@rpath/\([^ ]*\) .*|\1|p'); do
            if [ ! -e "$contents/Frameworks/$library" ] && [ "$(basename "$library")" != "$(basename "$plugin")" ]; then
                echo "left out: $plugin, without $library"
                rm "$plugin"
                again=yes
                break
            fi
        done
    done < <(find "$contents/PlugIns" -type f -name '*.dylib')
done
find "$contents" -type l ! -exec test -e {} \; -delete
cp LICENSE dist/macos/

# Whose libraries these are, and under which licenses.
mkdir dist/macos/licenses
formulae=$(for library in "$contents"/Frameworks/*; do
    for place in "$(brew --prefix)"/opt/*/lib/"$(basename "$library")"; do
        if [ -e "$place" ]; then basename "$(dirname "$(dirname "$place")")"; fi
    done
done | xargs brew info --json=v2 --formula | python3 -c 'import json, sys; print("\n".join(sorted({one["name"] for one in json.load(sys.stdin)["formulae"]})))')
{
    echo "The program itself: https://github.com/imkremen/torrent-quick, with qBittorrent as its submodule; every release has an archive of both."
    echo "The libraries inside come from Homebrew, not changed. Name, version, license, page and source of each:"
    echo
    echo "$formulae" | xargs brew info --json=v2 --formula | python3 -c '
import json, sys
for one in json.load(sys.stdin)["formulae"]:
    print(one["name"], one["versions"]["stable"], one["license"], one["homepage"], one["urls"]["stable"]["url"], sep="\n    ")'
} > dist/macos/licenses/libraries.txt
for one in $formulae; do
    find "$(brew --prefix "$one")/" -maxdepth 2 -type f \( -iname 'LICENSE*' -o -iname 'COPYING*' -o -iname 'NOTICE*' -o -iname 'COPYRIGHT*' \) | while IFS= read -r text; do
        mkdir -p "dist/macos/licenses/$one"
        cp "$text" "dist/macos/licenses/$one/"
    done
done
cat dist/macos/licenses/libraries.txt
ls dist/macos/licenses
codesign --force --deep --sign - dist/macos/Torrents.app
codesign --verify --deep --strict dist/macos/Torrents.app
ln -s /Applications dist/macos/Applications
hdiutil create -volname Torrents -srcfolder dist/macos -ov -format UDZO dist/torrent-quick.dmg
