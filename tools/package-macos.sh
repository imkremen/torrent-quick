#!/bin/bash
# Makes dist/torrent-quick.dmg of an existing build. Signed only for this computer: others have to allow it by hand.
set -euo pipefail
cd "$(dirname "$0")/.."
rm -rf dist/macos
mkdir -p dist/macos
cp -R build/torrent-quick.app dist/macos/Torrents.app
"$(qtpaths6 --query QT_INSTALL_BINS 2>/dev/null || dirname "$(command -v macdeployqt)")/macdeployqt" dist/macos/Torrents.app -qmldir=qml
cp LICENSE dist/macos/
codesign --force --deep --sign - dist/macos/Torrents.app
codesign --verify --deep --strict dist/macos/Torrents.app
ln -s /Applications dist/macos/Applications
hdiutil create -volname Torrents -srcfolder dist/macos -ov -format UDZO dist/torrent-quick.dmg
