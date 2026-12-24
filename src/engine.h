#pragma once

#include <QDir>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

#include "feeds.h"
#include "filemodel.h"
#include "finder.h"
#include "rowselection.h"
#include "setting.h"
#include "speed.h"
#include "torrentmodel.h"

/** What the window needs of an engine. The real one and the one that pretends both offer this. */
class Engine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Made at the start")
    Q_PROPERTY(TorrentModel *torrents READ torrents CONSTANT)
    Q_PROPERTY(RowSelection *selection READ selection CONSTANT)
    /** Everything rests, whatever single torrents are set to. */
    Q_PROPERTY(bool paused READ isPaused WRITE setPaused NOTIFY modeChanged)
    /** The second pair of speed limits is in force. */
    Q_PROPERTY(bool slow READ isSlow WRITE setSlow NOTIFY modeChanged)
    /**
     * Maps of "name", "count" and "filter", which TorrentModel takes; the first counts those that have none.
     * Behind the first of the trackers come three without a name, for their troubles.
     */
    Q_PROPERTY(QVariantList categories READ categories NOTIFY groupsChanged)
    Q_PROPERTY(QVariantList tags READ tags NOTIFY groupsChanged)
    Q_PROPERTY(QVariantList trackers READ trackers NOTIFY groupsChanged)
    Q_PROPERTY(SpeedLog *speeds READ speeds CONSTANT)
    /** What somebody looks at of the current torrent: files, trackers, peers, webSeeds, pieces or nothing. Only that is looked up. */
    Q_PROPERTY(QString followed READ followed WRITE setFollowed NOTIFY followedChanged)
    /**
     * Trackers, peers or webSeeds, when they are followed. Maps of "id", "cells" (texts), "keys" (to order by) and
     * "fixed" for those that can neither be copied nor removed.
     */
    Q_PROPERTY(QVariantList lines READ lines NOTIFY linesChanged)
    /** For PieceBar: 1 for each there, 0 for each missing, -1 for those on their way; and how many others have each. */
    Q_PROPERTY(QList<float> pieces READ pieces NOTIFY piecesChanged)
    Q_PROPERTY(QList<float> spread READ spread NOTIFY piecesChanged)
    /** The files of the current torrent, as long as they are followed. */
    Q_PROPERTY(FileModel *files READ files CONSTANT)
    /** The files of what look() has found. */
    Q_PROPERTY(FileModel *newFiles READ newFiles CONSTANT)
    Q_PROPERTY(QList<int> counts READ counts NOTIFY updated)
    Q_PROPERTY(QString down READ down NOTIFY updated)
    Q_PROPERTY(QString up READ up NOTIFY updated)
    /** False while the torrents of the last time are being loaded. */
    Q_PROPERTY(Feeds *feeds READ feeds NOTIFY readyChanged)
    Q_PROPERTY(Finder *finder READ finder NOTIFY readyChanged)
    Q_PROPERTY(bool locked READ isLocked NOTIFY lockedChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

public:
    enum Action { ForceStart, Recheck, Reannounce, QueueTop, QueueUp, QueueDown, QueueBottom };
    Q_ENUM(Action)

    explicit Engine(QObject *parent = nullptr);

    TorrentModel *torrents() { return &m_model; }
    RowSelection *selection() { return &m_selection; }
    QVariantList categories() const { return m_categories; }
    QVariantList tags() const { return m_tags; }
    QVariantList trackers() const { return m_trackers; }
    SpeedLog *speeds() { return &m_speeds; }
    QString followed() const { return m_followed; }
    void setFollowed(const QString &what);
    QVariantList lines() const { return m_lines; }
    QList<float> pieces() const { return m_pieces; }
    QList<float> spread() const { return m_spread; }
    FileModel *files() { return &m_files; }
    FileModel *newFiles() { return &m_newFiles; }
    QList<int> counts() const { return m_counts; }
    QString down() const;
    QString up() const;
    bool ready() const { return m_ready; }

    /** Both are there once the engine is ready. */
    virtual Feeds *feeds() const { return nullptr; }
    virtual Finder *finder() const { return nullptr; }

    /** Takes the path of a torrent file, a magnet link or an address, and what is usual for all else. Problems are told by failed(). */
    Q_INVOKABLE virtual void add(const QString &source, const QVariantMap &options = {}) = 0;
    /**
     * Looks at a source without adding it. What is found is told by looked(), more than once when it comes from the network,
     * and the files by newFiles. Then either addLooked() or dropLooked() has to follow.
     */
    Q_INVOKABLE virtual void look(const QString &source) = 0;
    /** Options are as in usualOptions(), and also name, category, tags, trust, sequential, firstLast, forced, downLimit, upLimit, limits. */
    Q_INVOKABLE virtual QString addLooked(const QVariantMap &options) = 0;
    Q_INVOKABLE virtual void dropLooked() = 0;
    /** folder, unfinished, unfinishedFolder, start, top, managed, stopAt (0 not, 1 metadata, 2 checked), layout (0 as it is, 1 with, 2 without a folder). */
    Q_INVOKABLE virtual QVariantMap usualOptions() const = 0;
    /** The folders that follow from a category. */
    Q_INVOKABLE virtual QVariantMap foldersOf(const QString &category, bool managed) const;

    /**
     * What is set for the selected torrents alone, without what differs between them: folder, unfinishedFolder, managed, downLimit, upLimit (KiB/s),
     * dht, pex, lsd, comment and limits: ratio, time and idle in minutes (-2 as usual, -1 none), mode, action, as the engine numbers them.
     */
    Q_INVOKABLE virtual QVariantMap limitsOfSelected() const;
    Q_INVOKABLE virtual QString setLimits(const QVariantMap &limits);
    /** A line of files. Returns what is wrong. */
    Q_INVOKABLE virtual QString renameFile(int row, const QString &name);

    /** Folders in which torrent files are looked for: maps of path and options. */
    Q_INVOKABLE virtual QVariantList watched() const;
    Q_INVOKABLE virtual QString watch(const QString &path, const QVariantMap &options);
    Q_INVOKABLE virtual void unwatch(const QString &path);

    /**
     * Makes a torrent of a file or folder: path, file (to write), format (0 v1, 1 v2, 2 both), pieceSize (0 as fits), private, dotfiles,
     * trackers and webSeeds (lists), comment, source, seed, forever. making() and made() tell how it goes.
     */
    Q_INVOKABLE virtual void make(const QVariantMap &job);
    Q_INVOKABLE virtual void stopMaking();
    Q_INVOKABLE virtual int piecesOf(const QVariantMap &job) const;
    Q_INVOKABLE virtual void startSelected() = 0;
    Q_INVOKABLE virtual void stopSelected() = 0;
    Q_INVOKABLE virtual void removeSelected(bool withFiles) = 0;
    Q_INVOKABLE virtual void act(Engine::Action action) = 0;
    /**
     * What a menu needs to know of the selected ones: sequential, firstLast, superSeeding, managed, and every tag under "tags",
     * each 0 for none, 1 for some, 2 for all; category (missing when they differ), metadata, queueing.
     */
    Q_INVOKABLE virtual QVariantMap optionsOfSelected() const = 0;
    /** One of: sequential, firstLast, superSeeding, managed. */
    Q_INVOKABLE virtual void setOption(const QString &name, bool on) = 0;
    Q_INVOKABLE virtual void rename(const QString &name) = 0;
    /** Moves the files. */
    Q_INVOKABLE virtual void moveTo(const QString &folder) = 0;
    Q_INVOKABLE virtual void setCategory(const QString &name) = 0;
    Q_INVOKABLE virtual void setTag(const QString &name, bool on) = 0;
    Q_INVOKABLE virtual void exportTo(const QString &folder) = 0;
    /** Of the selected ones, a line for each: name, hash or magnet. */
    Q_INVOKABLE void copy(const QString &what) const;
    /** Shows the files of the current torrent in the file manager. */
    Q_INVOKABLE void openFolder() const;
    /** Opens the file of the selected torrent, or its folder when there are several. */
    Q_INVOKABLE void openContent();
    /** Lines for a table: "messages" (with level from 0 usual to 3 error) or "peers" that were kept out. */
    Q_INVOKABLE virtual QVariantList journal(const QString &kind) const { Q_UNUSED(kind); return {}; }
    /** Maps of name and value; a heading has no value. */
    Q_INVOKABLE virtual QVariantList statistics() const { return {}; }
    /** The versions of what this program stands on. */
    Q_INVOKABLE virtual QString madeOf() const;
    /** state: 0 not connected, 1 others cannot connect to here, 2 they can; nodes: of the DHT, -1 when it is off. */
    Q_INVOKABLE virtual QVariantMap connection() const { return {{QStringLiteral("state"), 2}, {QStringLiteral("nodes"), -1}}; }
    /** Does what allDone() has asked for. The computer is only switched off after end(), so the program has to end then. */
    Q_INVOKABLE virtual void finishWith(const QString &action) { Q_UNUSED(action); }
    /** Writes everything and closes, which can take some seconds. Nothing may be asked of the engine afterwards. */
    virtual void end() {}
    /** After alreadyHere(): gives the trackers and web seeds of the second source to the torrent. */
    Q_INVOKABLE virtual void mergeTrackers() {}
    /** After moreInside(): adds the torrent files that lie in a finished torrent. */
    Q_INVOKABLE virtual void addInside(int id) { Q_UNUSED(id); }

    /** Another program whose torrents can be brought here: see TakeOver::find(). */
    Q_INVOKABLE virtual QVariantMap otherProgram(const QString &folder) const { Q_UNUSED(folder); return {}; }
    /** Happens at the next start. Returns what is wrong. */
    Q_INVOKABLE virtual QString takeOver(const QVariantMap &wanted) { Q_UNUSED(wanted); return {}; }

    // The password only keeps others from the window; the files stay open to everybody who can read them.
    virtual bool isLocked() const { return false; }
    Q_INVOKABLE virtual bool hasPassword() const { return false; }
    /** An empty one takes it away. */
    Q_INVOKABLE virtual void setPassword(const QString &password) { Q_UNUSED(password); }
    Q_INVOKABLE virtual void lock() {}
    Q_INVOKABLE virtual bool unlock(const QString &password) { Q_UNUSED(password); return true; }
    /** For the foot of the window: free room on the disk, the own address. Empty when not known. */
    Q_INVOKABLE virtual QString freeSpace() const { return {}; }
    Q_INVOKABLE virtual QString ownAddress() const { return {}; }
    /** Opens a line of files with the program for it, or shows it in the file manager. */
    Q_INVOKABLE void openFile(int row, bool inFolder = false);

    /** Makes a category or changes its folder; returns what is wrong. */
    /** folder, unfinished and unfinishedFolder, limits */
    Q_INVOKABLE virtual QString putCategory(const QString &name, const QVariantMap &options) = 0;
    Q_INVOKABLE virtual QVariantMap categoryOptions(const QString &name) const = 0;
    Q_INVOKABLE virtual void removeCategory(const QString &name) = 0;
    Q_INVOKABLE virtual QString addTag(const QString &name) = 0;
    Q_INVOKABLE virtual void removeTag(const QString &name) = 0;

    /**
     * Trackers, peers (address:port) or webSeeds, one on a line, for all selected torrents. Returns what is wrong; then nothing
     * was added. An empty line begins the next tier of trackers.
     */
    Q_INVOKABLE virtual QString addLines(const QString &kind, const QString &text) = 0;
    /** By their ids, from the current torrent. Peers are banned, from all torrents and for good. */
    Q_INVOKABLE virtual void removeLines(const QString &kind, const QStringList &ids) = 0;
    Q_INVOKABLE virtual void askTrackers(const QStringList &ids) = 0;
    /** Of the current torrent, in the way of addLines(). */
    Q_INVOKABLE virtual QString trackersText() const = 0;
    Q_INVOKABLE virtual QString setTrackersText(const QString &text) = 0;
    Q_INVOKABLE static void copyText(const QString &text);

    virtual bool isPaused() const = 0;
    virtual void setPaused(bool paused) = 0;
    virtual bool isSlow() const = 0;
    virtual void setSlow(bool slow) = 0;

    /** Everything about the torrent of a row, ready to be shown. */
    Q_INVOKABLE QVariantMap details(int row) const;
    /** The present values by key; the keys are those of settingLines(). */
    Q_INVOKABLE QVariantMap settings() const;
    /** What can be set, in order: page, group, key, name, hint, kind, least, most, optional, needs, choices, value. */
    Q_INVOKABLE QVariantList settingLines() const;
    /** Presses a button among the settings. */
    Q_INVOKABLE QString actSetting(const QString &key);
    /** Sets those that are given. Returns what is wrong; then nothing has been changed. Empty when all is well. */
    Q_INVOKABLE QString change(const QVariantMap &settings);

signals:
    void updated();
    void readyChanged();
    void failed(const QString &what);
    void followedChanged();
    void linesChanged();
    void piecesChanged();
    void groupsChanged();
    void modeChanged();
    void finished(const QString &name);
    void added(const QString &name);
    void journalChanged();
    void lockedChanged();
    /** exit, suspend, hibernate, shutdown or reboot is wanted, as everything is finished. */
    void allDone(const QString &action);
    void alreadyHere(const QString &name);
    void moreInside(int id, const QString &name, int count);
    /** source, name, size, hash, comment, creator, date, private, known (its files are), waiting (for what); or problem. */
    void looked(const QVariantMap &about);
    void making(int percent);
    /** problem is empty when it has been made. */
    void made(const QString &file, const QString &problem);

protected:
    /** Shows these torrents and speeds. */
    void show(const QList<Torrent> &torrents);
    void setReady();
    QList<int> selectedIds() const;
    /** Names have changed. */
    void readFilesAgain();
    /** 0 when there is none. */
    int currentId() const;
    /** Answers to askFor(); they are left alone when somebody looks at something else by now. */
    void tell(int id, const QString &kind, const QVariantList &lines);
    void tellPieces(int id, const QList<float> &pieces, const QList<float> &spread);
    static QVariantMap line(const QString &id, const QStringList &cells, const QVariantList &keys, bool fixed = false);
    /** Looks up trackers, peers, webSeeds or pieces and tells them, now or later. */
    virtual void askFor(int id, const QString &kind) = 0;
    /** Those that exist, with or without torrents, in any order. */
    virtual QStringList categoryNames() const = 0;
    virtual QStringList tagNames() const = 0;
    /** hash or magnet */
    virtual QString textOf(int id, const QString &what) const = 0;
    /** Where the file with this path among those of the torrent lies now. */
    virtual QString placeOf(int id, const QString &path) const;
    /** The file or folder that holds what was downloaded. */
    virtual QString contentOf(int id) const = 0;
    virtual QList<TorrentFile> filesOf(int id) const = 0;
    virtual QList<TorrentFileState> fileStatesOf(int id) const = 0;
    virtual void setNewPriority(const QList<int> &files, int priority) = 0;
    virtual void setFilePriority(int id, const QList<int> &files, int priority) = 0;
    virtual QList<Setting> settingList() const = 0;
    /** The values have been looked at already, but for what only the engine can know. */
    virtual QString apply(const QList<Setting> &changed, const QVariantMap &values) = 0;
    /** For details(): comment, maker, connections, pieces, wasted, problem; what is empty is not shown. */
    virtual QVariantMap moreDetails(int id) const;

private:
    void refreshFiles();
    void refreshFollowed();
    void countGroups(const QList<Torrent> &torrents);

    TorrentModel m_model;
    RowSelection m_selection {&m_model};
    QVariantList m_categories;
    QVariantList m_tags;
    FileModel m_files;
    int m_filesOf = 0;
    bool m_filesStale = false;
    QVariantList m_trackers;
    SpeedLog m_speeds;
    QString m_followed;
    QString m_followedBefore;
    int m_followedOf = 0;
    QTimer m_looking;
    QVariantList m_lines;
    QList<float> m_pieces;
    QList<float> m_spread;
    FileModel m_newFiles;
    QList<int> m_counts;
    qint64 m_down = 0;
    qint64 m_up = 0;
    bool m_ready = false;
};
