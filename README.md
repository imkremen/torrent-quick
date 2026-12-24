# torrent-quick (working name)

A torrent client with a window in Qt Quick that is meant to look at home on Windows, macOS and Linux.
The engine is the one of qBittorrent, taken as it is; the window is new. Not made by, nor connected with, the qBittorrent project.

- Does what qBittorrent does: torrents and their files, trackers and peers, categories and tags, queue and limits, RSS with rules, search with plugins, web interface
- Light and dark as in the system, with its accent colour
- Fast with many thousands of torrents
- Can take over torrents and settings of an installed qBittorrent, without changing anything there

Settings and torrents are kept under its own name. A folder `profile` beside the program makes it portable.

Do not let this program and qBittorrent work on the same torrents at the same time: both would write into the same files.

Finished packages are under [Releases](https://github.com/imkremen/torrent-quick/releases). They are not signed. What is planned is in [PLAN.md](PLAN.md).

## Build

Needs CMake, a C++20 compiler, Qt (`CMakeLists.txt` says from which version on), libtorrent-rasterbar, Boost, OpenSSL and zlib.

    git submodule update --init
    cmake -S . -B build && cmake --build build
    ctest --test-dir build
    ./build/torrent-quick

`-DENGINE=OFF` builds the window alone, with made-up torrents, in seconds. `torrent-quick --help` lists the options, among them `--profile` to keep everything in one folder and `--demo` for made-up torrents.

On Windows this is done in the UCRT64 shell of [MSYS2](https://www.msys2.org), with the packages that [the build on GitHub](.github/workflows/build.yml) installs. The scripts in `tools` make the packages for each system.

Texts for translators are in `i18n`, one file for each language; Qt Linguist opens them.

## How it is put together

- `engine` is qBittorrent as a git submodule. Only its `src/base` is built, and nothing in it is changed.
- `src/engine.h`, `src/torrentlist.h` and `src/adding.h` say what the window needs of an engine. Files that begin with `qbt` do it with the real one, files that begin with `demo` pretend.
- `qml` is the window; `qml/Look.qml` holds all colours and measures.
- `test` uses the window with mouse and keyboard, the engine with a second client, and finished packages.

License: GPL-3.0-or-later. The icons are the ones of qbittorrent-themes.
