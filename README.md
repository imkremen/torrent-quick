# torrent-quick (working name)

A trial: can Qt Quick show a list of torrents as well as Qt Widgets do, and look at home on Windows, macOS and Linux?
There is no engine yet. The torrents are made up by `src/demo.cpp`; qBittorrent's `src/base` is meant to take its place.

- Order, search, filters, columns that can be moved, resized (double click: usual width) and hidden (right click on a title)
- Selection by click, Ctrl, Shift, dragging, arrows, Page Up/Down, Home/End, Ctrl+A; Ctrl+F searches, Delete removes
- Light and dark as in the system, at once when it changes; the accent colour of the system on Windows and macOS

## Build

Needs CMake, a C++20 compiler and Qt 6.10 with Quick, Quick Controls and Svg.

    cmake -S . -B build && cmake --build build
    ./build/torrent-quick --count 20000
    ./build/torrent-quick --look mac --scheme light     # fluent, mac or plain
    ./build/torrent-quick --measure                     # speed of the list
    ctest --test-dir build

## How it is put together

- `src/torrentmodel` — filter, search and order in one model. QSortFilterProxyModel took about 700–1000 ms for one update of 20,000 torrents, this one about 6 ms.
- `src/rowselection` — selection of whole rows
- `qml/Look.qml` — all colours and measures of the three looks; no other file names a colour
- `test/tst_window.cpp` — uses the real window with mouse and keyboard

## Not done or not known

- Not yet built or looked at on Windows and macOS; Mica is missing.
- Widths and order of columns are not kept between starts.
- Accessibility has not been tried with a screen reader.

License: GPL-3.0-or-later. The icons are the ones of qbittorrent-themes.
