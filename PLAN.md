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
| 8 | Languages, taking over torrents of an installed qBittorrent, accessibility, installers | |
| 9 | macOS, last, on the machines of GitHub | |

Not taken over on purpose: `.qbtheme` files, which describe the old window, and the donation page and update check of qBittorrent.
A list "is there / is missing" of every single function is kept here from stage 2 on.

## To remember

- Stage 3, making torrents: `lt::set_piece_hashes` of libtorrent 2.1.3 (MSYS2) crashes on Windows shortly after it is done, as its threads outlive what they use. Seen 8 times out of 8 when called again and again; downloading and seeding sessions were fine 120 times out of 120. The engine makes torrents with it, so this needs another libtorrent or a process of its own.
- `TableView.moveColumn` of Qt 6.12.1 makes the next added row crash; the model keeps the order of columns instead.
