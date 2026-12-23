#!/bin/bash
# Puts the program with everything it needs into dist/torrent-quick. Run in the UCRT64 shell of MSYS2 after a build.
set -eo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."
out=dist/torrent-quick
bin=/ucrt64/bin
rm -rf "$out"
mkdir -p "$out/licenses"
cp build/torrent-quick.exe LICENSE "$out"
strip "$out/torrent-quick.exe"
windeployqt6 --qmldir qml --no-translations --no-system-d3d-compiler --no-opengl-sw --no-compiler-runtime \
    --skip-plugin-types qmltooling,generic,networkinformation "$out/torrent-quick.exe" > /dev/null
printf '[Paths]\nPrefix=.\nPlugins=.\nQmlImports=qml\n' > "$out/qt.conf"
# The window has a look of its own, over Basic; the other styles of Qt are not used.
for style in FluentWinUI3 Fusion Imagine Material Universal Windows Native; do
    rm -rf "$out/qml/QtQuick/Controls/$style" "$out/Qt6QuickControls2$style.dll" "$out/Qt6QuickControls2${style}StyleImpl.dll"
done
rm -rf "$out/qml/QtQuick/NativeStyle" "$out/Qt6QuickNativeStyle.dll" "$out"/qml/QtQuick/{LocalStorage,Particles,VectorImage,tooling}

# windeployqt knows the libraries of Qt only. The others are followed until none is missing.
todo=$(find "$out" -name '*.dll' -o -name '*.exe')
while [ -n "$todo" ]; do
    needed=$(echo "$todo" | xargs objdump -p | sed -n 's/^\s*DLL Name: //p' | sort -u)
    todo=
    for one in $needed; do
        if [ ! -e "$out/$one" ] && [ -e "$bin/$one" ]; then
            cp "$bin/$one" "$out"
            todo+="$out/$one"$'\n'
        fi
    done
done

# Whose libraries these are, and under which licenses.
packages=$(cd "$out"; for one in *.dll; do if [ -e "$bin/$one" ]; then echo "$bin/$one"; fi; done | xargs pacman -Qqo | sort -u)
pacman -Qi $packages | grep -E '^(Name|Version|URL|Licenses|$)' > "$out/licenses/libraries.txt"
for package in $packages; do
    folder="/ucrt64/share/licenses/${package#mingw-w64-ucrt-x86_64-}"
    if [ -d "$folder" ]; then cp -r "$folder" "$out/licenses/"; fi
done
du -sh "$out"
