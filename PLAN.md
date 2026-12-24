# Plan

The aim: everything qBittorrent 5.3.1 can do, in a window of our own. The engine can do nearly all of it already; what is missing are windows.

| Stage | What | State |
|---|---|---|
| 0 | List, order, search, status filters, add, remove, files, basic settings, Windows folder | done |
| 1 | Whole menu of a torrent, categories, tags, tray, notifications, layout kept, a second start hands over | done |
| 2 | Trackers, peers, web seeds, speed graph, piece map, all 37 columns, tracker filters | done |
| 3 | Full window for adding, watched folders, limits of one torrent, making torrents | done |
| 4 | All settings (about 170 fields and 90 advanced rows) with a search | done |
| 5 | RSS: feeds, articles, rules for downloading | done |
| 6 | Search with the Python plugins of qBittorrent | done |
| 7 | Log, statistics, lock with a password, switching off when done, file associations, web interface | done |
| 8 | Languages, taking over torrents of an installed qBittorrent, accessibility, installers | done, but for an installer on Windows |
| 9 | macOS, last, on the machines of GitHub | done: built, tested and packed on macOS 15 and 26 at GitHub; not on Intel |

Not taken over on purpose: `.qbtheme` files, which describe the old window, and the donation page and update check of qBittorrent.

## What is there and what is missing

There, as in qBittorrent, unless something is said:

- **List**: all columns, order, search, filters by state, category, tag and tracker, whole menu of a torrent, queue, limits, double click, colours, statistics, log with peers kept out, lock, tray, notifications
- **Details**: general, piece maps, trackers, peers, web seeds, speed graph, files with priorities and renaming
- **Adding**: files, links, hashes, addresses, drop, command line, window with all options, watched folders, trackers of a second source, torrents inside torrents
- **Making torrents**: v1, v2, both; piece size, private, trackers, web seeds, comment, source
- **RSS and search**: feeds, folders, articles, rules with import and export; plugins, searches kept, filters
- **Settings**: everything the engine can be told, and the advanced ones, with a search
- **Web interface**: the one of qBittorrent, with its languages
- **Desktop**: start with the computer, open files and links, stay awake, sleep or switch off when done, letters, programs started for torrents, portable folder `profile`, second start
- **Command line**: `--profile`, `--configuration`, `--save-path`, `--category`, `--add-stopped`, `--skip-hash-check`, `--sequential`, `--first-and-last`, `--skip-dialog`

Missing:

- Languages of the window other than English and Ukrainian. Each needs one `i18n/torrent-quick_*.ts`; the texts are new, so those of qBittorrent do not fit.
- Installer for Windows. NSIS would do, which has to be downloaded first.
- Signed programs for Windows and macOS: both need a certificate that costs money.
- Choice of another icon for the tray, and speeds drawn into it
- `--relative-fastresume`, `--webui-port` and `--torrenting-port`; the ports are in the settings
- Taking over the settings of the old window itself and of its web interface

Better before the program grows further:

- `Engine` is one wide interface; split it into list, adding and session when it is next touched, and map the numbers of the engine (share limits, layout, stop condition) onto names of our own, so that a newer engine cannot change what is stored.
- `Demo` answers with success where it has nothing: one set of tests that runs against both would keep them alike.
- The settings carry the number of qBittorrent's format (`Meta/MigrationVersion`) and `window.ini` one of its own, but nothing reads them yet. With the first engine whose number is higher than 12 the steps of its `app/upgrade.cpp` are needed.
- With some thousand new torrents the first end takes half a minute, as the engine writes one file for each.

Tried only by programs, never by a person: sleeping and switching off, letters, notifications, the tray on Linux, file associations on a real system. On macOS nobody has used the program yet: only the tests and pictures from GitHub.

## To remember

- The tests make their torrents without `lt::set_piece_hashes` too, and with whole pieces per file.
- A field for a password has no name for screen readers in Qt, so it stands in the description, which Qt tells from 6.12 on; `Accessible.name` set where a control is used does not win over the one inside the control.
- libtorrent 2.1.3 of MSYS2 mixes two kinds of threads: Boost.Asio's timer thread is started as `win_thread` in one part of it and waited for with `pthread_join` in another, so memory is freed under a running thread. Under load 5 of 8 runs of the test that opens and closes the engine often crashed; `src/threads.cpp` makes it wait, and then none of 32 did. `lt::set_piece_hashes` crashed for the same reason. It can go when the package is built right.
- `TableView.moveColumn` of Qt 6.12.1 makes the next added row crash; the model keeps the order of columns instead.
