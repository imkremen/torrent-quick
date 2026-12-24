# torrent-quick (working name)

A torrent client with a window in Qt Quick that is meant to look at home on Windows, macOS and Linux.
The engine is the one of qBittorrent 5.3.1, taken as it is; the window is new. Not made by, nor connected with, the qBittorrent project.

- Adds torrent files, magnet links, hashes and addresses: by the + button, by dropping them on the window or on the command line; watches folders; makes torrents
- Everything about a torrent: pieces, trackers, peers, web seeds, speed graph, files as a tree with priorities
- Whole menu of a torrent, categories, tags, queue, limits
- RSS with rules for downloading, and search with the plugins of qBittorrent (needs Python)
- All settings of the engine on nine pages, with a search over them
- The web interface of qBittorrent, off until it is turned on
- Icon beside the clock, notifications, log, statistics, a password for the window, sleep or switch off when all is done
- Takes over torrents, categories, feeds, rules and settings of an installed qBittorrent, without changing anything there
- English and Ukrainian
- Order, search, filters, columns that can be moved, resized (double click: usual width) and hidden (right click on a title)
- Selection by click, Ctrl, Shift, dragging, arrows, Page Up/Down, Home/End, Ctrl+A; Ctrl+O opens torrent files, Ctrl+Shift+O adds links, Ctrl+Shift+P pauses everything, F2 renames, Ctrl+Q quits, Ctrl+comma opens the settings, Ctrl+L locks the window, Alt+1 to 3 switches between torrents, RSS and search, Ctrl+F searches, Delete removes
- Light and dark as in the system; the accent colour of the system on Windows and macOS
- On Windows 11: Mica behind the panels and the Segoe UI Variable font

Settings and torrents are kept under its own name, apart from an installed qBittorrent. A folder `profile` beside the program makes it portable.

Do not let this program and qBittorrent work on the same torrents at the same time: both would write into the same files.

## Build

Needs CMake, a C++20 compiler, Qt 6.10 (Quick, Quick Controls, Widgets, Network, Svg, Sql, Xml, Linguist Tools), libtorrent-rasterbar 2.0.10, Boost, OpenSSL and zlib.

    git submodule update --init
    cmake -S . -B build && cmake --build build
    ./build/torrent-quick
    ./build/torrent-quick --profile some/folder          # keep everything in one folder
    ./build/torrent-quick --demo 20000 --look mac        # made-up torrents, no engine; fluent, mac or plain
    ./build/torrent-quick --measure                      # speed of the list
    ctest --test-dir build

`-DENGINE=OFF` builds the window alone, with made-up torrents, in seconds.

### Windows

In the UCRT64 shell of [MSYS2](https://www.msys2.org):

    P=mingw-w64-ucrt-x86_64
    pacman -S $P-{gcc,cmake,ninja,qt6-declarative,qt6-svg,qt6-tools,libtorrent-rasterbar,boost,openssl,zlib}
    cmake -G Ninja -S . -B build && cmake --build build
    tools/package-windows.sh

The last line makes `dist/torrent-quick`, a folder that runs on its own.

### Packages for Linux and macOS

`tools/package-linux.sh` makes a `.deb` for the release it was built on, `tools/package-macos.sh` a `.dmg` that is signed for this computer only. It needs a Mac with an Apple processor and the release of macOS it was built on, or a later one.

### Languages

    lupdate -locations none -no-obsolete src qml -ts i18n/torrent-quick_uk.ts

puts new texts into a file for translators; Qt Linguist opens it. Another language is another file there.

## How it is put together

- `engine` — qBittorrent as a git submodule. Only its `src/base` is built, and nothing in it is changed. For a newer release, check out its tag there and run the tests.
- `src/engine`, `src/torrentlist`, `src/adding` — what the window needs of an engine: the whole, its torrents, and new ones. `src/qbtengine`, `src/qbtlist`, `src/qbtadding` are the real ones, `src/demo`, `src/demolist`, `src/demoadding` pretend
- `src/options` — how the numbers of qBittorrent's engine are called here; no other part of the program sees them
- `src/torrentmodel` — filter, search and order in one model. QSortFilterProxyModel took about 700–1000 ms for one update of 20,000 torrents, this one needs 1–6 ms, and the window some 10–35 ms to show it.
- `src/backdrop` — what only Windows 11 needs
- `src/tray`, `src/handover`, `src/memory` — icon beside the clock, second start, what the window remembers
- `src/qbtsettings` — the list of all settings, from which the window draws its pages; `src/qbtfeeds`, `src/qbtfinder` — RSS and search; `src/host` — what the engine expects of a program around it
- `src/takeover` — brings torrents of an installed qBittorrent; `src/desktop` — start with the computer, file associations
- `src/filemodel` — the files of a torrent as a tree
- `src/rowselection` — selection of whole rows
- `qml/Look.qml` — all colours and measures of the three looks
- `test/tst_window` uses the window with mouse and keyboard, in every look, language and size; `test/tst_engine` downloads from a second client over 127.0.0.1; `test/both.h` holds the rules that both of them check, one with the pretended engine and one with the real one; `test/package.py` uses a finished package by its command line and web interface, also when it is killed, the system ends or its files are spoiled

## Not done or not known

- What is still missing next to qBittorrent is listed in [PLAN.md](PLAN.md).
- On macOS it is built and tested only on the machines of GitHub; nobody has used it on a Mac yet. The Windows program is not signed and has no installer.
- Other clients see it as qBittorrent, since the engine says so.
- When the program is killed, the progress of up to the last hour is not saved; what was downloaded since then is downloaded again. The setting “Save the state every” makes that shorter. Ending it, logging out and switching off save everything.

License: GPL-3.0-or-later. The icons are the ones of qbittorrent-themes.
