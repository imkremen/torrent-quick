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
codesign --force --deep --sign - dist/macos/Torrents.app
codesign --verify --deep --strict dist/macos/Torrents.app
ln -s /Applications dist/macos/Applications
hdiutil create -volname Torrents -srcfolder dist/macos -ov -format UDZO dist/torrent-quick.dmg
