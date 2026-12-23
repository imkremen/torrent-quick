#!/bin/bash
# Makes dist/torrent-quick_*.deb of an existing build. It fits the release of Debian or Ubuntu whose libraries it was built with.
set -euo pipefail
cd "$(dirname "$0")/.."
version=$(sed -n 's/^project(torrent-quick VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
architecture=$(dpkg --print-architecture)
out=dist/deb
rm -rf "$out"
DESTDIR="$PWD/$out" cmake --install build --prefix /usr > /dev/null
strip "$out/usr/bin/torrent-quick"
mkdir -p "$out/DEBIAN"

# The modules of QML are loaded by name while running, so nothing tells of them but this list.
modules=$(sed -n 's/^import \(Qt[A-Za-z.]*\).*/\1/p' qml/*.qml | sort -u | sed "s/^QtQuick\.Controls\..*/QtQuick.Controls/" | sort -u)
needed="libqt6core6t64 (>= 6.10), libqt6widgets6, libqt6svg6, libqt6quickcontrols2-6, libqt6quick6, libqt6dbus6, libqt6network6, libqt6sql6-sqlite, libqt6xml6, qt6-svg-plugins, qt6-qpa-plugins, libtorrent-rasterbar2.0t64, libssl3t64, zlib1g, libstdc++6, libc6"
for module in $modules; do
    needed+=", qml6-module-$(echo "$module" | tr '[:upper:].' '[:lower:]-')"
done
cat > "$out/DEBIAN/control" <<X
Package: torrent-quick
Version: $version
Architecture: $architecture
Maintainer: Volodymyr Hrebnov
Section: net
Priority: optional
Depends: $needed
Recommends: python3, qt6-wayland
Installed-Size: $(du -sk "$out/usr" | cut -f1)
Description: torrent client with a window in Qt Quick
 It uses the unchanged engine of qBittorrent and a window of its own.
 It is not made by the qBittorrent project.
X
dpkg-deb --build --root-owner-group "$out" "dist/torrent-quick_${version}_$architecture.deb"
rm -rf "$out"
