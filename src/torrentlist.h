#pragma once

#include <QTimer>
#include <QVariantMap>

#include "filemodel.h"
#include "rowselection.h"
#include "torrentmodel.h"

/** The torrents that are there: which of them are shown and selected, what is known of the current one, and what can be done with them. */
class TorrentList : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes with the engine")
    Q_PROPERTY(TorrentModel *torrents READ torrents CONSTANT)
    Q_PROPERTY(RowSelection *selection READ selection CONSTANT)
    /**
     * Maps of "name", "count" and "filter", which TorrentModel takes; the first counts those that have none.
     * Behind the first of the trackers come three without a name, for their troubles.
     */
    Q_PROPERTY(QVariantList categories READ categories NOTIFY groupsChanged)
    Q_PROPERTY(QVariantList tags READ tags NOTIFY groupsChanged)
    Q_PROPERTY(QVariantList trackers READ trackers NOTIFY groupsChanged)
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
    /** The files of the current torrent, when they are followed; else those that were followed last. */
    Q_PROPERTY(FileModel *files READ files CONSTANT)
    Q_PROPERTY(QList<int> counts READ counts NOTIFY updated)
    Q_PROPERTY(QString down READ down NOTIFY updated)
    Q_PROPERTY(QString up READ up NOTIFY updated)

public:
    enum Action { ForceStart, Recheck, Reannounce, QueueTop, QueueUp, QueueDown, QueueBottom };
    Q_ENUM(Action)

    explicit TorrentList(QObject *parent = nullptr);

    TorrentModel *torrents() { return &m_model; }
    RowSelection *selection() { return &m_selection; }
    QVariantList categories() const { return m_categories; }
    QVariantList tags() const { return m_tags; }
    QVariantList trackers() const { return m_trackers; }
    QString followed() const { return m_followed; }
    void setFollowed(const QString &what);
    QVariantList lines() const { return m_lines; }
    QList<float> pieces() const { return m_pieces; }
    QList<float> spread() const { return m_spread; }
    FileModel *files() { return &m_files; }
    QList<int> counts() const { return m_counts; }
    QString down() const;
    QString up() const;

    // For the selected torrents

    Q_INVOKABLE virtual void startSelected() = 0;
    Q_INVOKABLE virtual void stopSelected() = 0;
    Q_INVOKABLE virtual void removeSelected(bool withFiles) = 0;
    Q_INVOKABLE virtual void act(TorrentList::Action action) = 0;
    /**
     * What a menu needs to know of the selected ones: sequential, firstLast, superSeeding, managed, and every tag under "tags",
     * each 0 for none, 1 for some, 2 for all; category (missing when they differ), metadata, queueing.
     */
    Q_INVOKABLE virtual QVariantMap optionsOfSelected() const = 0;
    /** One of: sequential, firstLast, superSeeding, managed. */
    Q_INVOKABLE virtual void setOption(const QString &name, bool on) = 0;
    /**
     * What is set for the selected torrents alone, without what differs between them: folder, unfinishedFolder, managed, downLimit, upLimit (KiB/s),
     * dht, pex, lsd, comment, limits as in Adding::addLooked(); and whether all are private.
     */
    Q_INVOKABLE virtual QVariantMap limitsOfSelected() const = 0;
    /** Returns what is wrong; then nothing has been changed. */
    Q_INVOKABLE virtual QString setLimits(const QVariantMap &limits) = 0;
    /** Moves the files. */
    Q_INVOKABLE virtual void moveTo(const QString &folder) = 0;
    /** Only one that exists. */
    Q_INVOKABLE virtual void setCategory(const QString &name) = 0;
    Q_INVOKABLE virtual void setTag(const QString &name, bool on) = 0;
    Q_INVOKABLE virtual void exportTo(const QString &folder) = 0;
    /** A line for each: name, hash or magnet. */
    Q_INVOKABLE void copy(const QString &what) const;
    /** How large the selected torrents are together, or all that are shown; and how much of it is there. */
    Q_INVOKABLE QString sizeOf(bool selected) const;
    /**
     * Trackers, peers (address:port) or webSeeds, one on a line. Returns what is wrong; then nothing was added. An empty line
     * begins the next tier of trackers.
     */
    Q_INVOKABLE virtual QString addLines(const QString &kind, const QString &text) = 0;

    // For the current torrent

    /** An empty name changes nothing. */
    Q_INVOKABLE virtual void rename(const QString &name) = 0;
    /** A line of files. Returns what is wrong. */
    Q_INVOKABLE virtual QString renameFile(int row, const QString &name) = 0;
    /** By their ids. Peers are banned, from all torrents and for good. */
    Q_INVOKABLE virtual void removeLines(const QString &kind, const QStringList &ids) = 0;
    Q_INVOKABLE virtual void askTrackers(const QStringList &ids) = 0;
    /** In the way of addLines(). */
    Q_INVOKABLE virtual QString trackersText() const = 0;
    Q_INVOKABLE virtual QString setTrackersText(const QString &text) = 0;
    /** Shows its files in the file manager. */
    Q_INVOKABLE void openFolder() const;
    /** Opens its file, or its folder when there are several. */
    Q_INVOKABLE void openContent();
    /** Opens a line of files with the program for it, or shows it in the file manager. */
    Q_INVOKABLE void openFile(int row, bool inFolder = false);

    /** Everything about the torrent of a row, ready to be shown. */
    Q_INVOKABLE QVariantMap details(int row) const;

    // Categories and tags

    /** Makes a category or changes it: folder, unfinished and unfinishedFolder, limits. Returns what is wrong. */
    Q_INVOKABLE virtual QString putCategory(const QString &name, const QVariantMap &options) = 0;
    Q_INVOKABLE virtual QVariantMap categoryOptions(const QString &name) const = 0;
    Q_INVOKABLE virtual void removeCategory(const QString &name) = 0;
    Q_INVOKABLE virtual QString addTag(const QString &name) = 0;
    Q_INVOKABLE virtual void removeTag(const QString &name) = 0;

signals:
    void updated();
    void followedChanged();
    void linesChanged();
    void piecesChanged();
    void groupsChanged();
    void finished(const QString &name);
    void added(const QString &name);
    void failed(const QString &what);

protected:
    /** Shows these torrents and their speeds. */
    void show(const QList<Torrent> &torrents);
    QList<int> selectedIds() const;
    /** Names have changed. */
    void readFilesAgain();
    /** 0 when there is none. */
    int currentId() const;
    /** Answers to askFor(); they are left alone when somebody looks at something else by now. */
    void tell(int id, const QString &kind, const QVariantList &lines);
    void tellPieces(int id, const QList<float> &pieces, const QList<float> &spread);
    static QVariantMap line(const QString &id, const QStringList &cells, const QVariantList &keys, bool fixed = false);
    /** What to tell when one of the lines is no address of a tracker, web seed or peer; empty when all is well. */
    static QString wrongAddress(const QString &kind, const QString &text);
    static QStringList linesOf(const QString &text);
    /** Looks up trackers, peers, webSeeds or pieces and tells them, now or later. */
    virtual void askFor(int id, const QString &kind) = 0;
    /** Those that exist, with or without torrents, in any order. */
    virtual QStringList categoryNames() const = 0;
    virtual QStringList tagNames() const = 0;
    /** hash or magnet */
    virtual QString textOf(int id, const QString &what) const = 0;
    /** Where the file with this path among those of the torrent lies now. */
    virtual QString placeOf(int id, const QString &path) const = 0;
    /** The file or folder that holds what was downloaded. */
    virtual QString contentOf(int id) const = 0;
    virtual QList<TorrentFile> filesOf(int id) const = 0;
    virtual QList<TorrentFileState> fileStatesOf(int id) const = 0;
    virtual void setFilePriority(int id, const QList<int> &files, int priority) = 0;
    /** For details(): comment, creator, connections, pieces, wasted, problem; what is empty is not shown. */
    virtual QVariantMap moreDetails(int id) const = 0;

private:
    void refreshFiles();
    void refreshFollowed();
    void countGroups(const QList<Torrent> &torrents);

    TorrentModel m_model;
    RowSelection m_selection {&m_model};
    QVariantList m_categories;
    QVariantList m_tags;
    QVariantList m_trackers;
    FileModel m_files;
    int m_filesOf = 0;
    bool m_filesStale = false;
    QString m_followed;
    QString m_followedBefore;
    int m_followedOf = 0;
    QTimer m_looking;
    QVariantList m_lines;
    QList<float> m_pieces;
    QList<float> m_spread;
    QList<int> m_counts;
    qint64 m_down = 0;
    qint64 m_up = 0;
};
