#pragma once

#include <QDir>
#include <QSet>
#include <QUrl>
#include <QVariantMap>

#include "filemodel.h"
#include "rowselection.h"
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
    /** Maps of "name" and "count"; the first counts those that have none. */
    Q_PROPERTY(QVariantList categories READ categories NOTIFY groupsChanged)
    Q_PROPERTY(QVariantList tags READ tags NOTIFY groupsChanged)
    /** The files of the current torrent, as long as they are followed. */
    Q_PROPERTY(FileModel *files READ files CONSTANT)
    Q_PROPERTY(bool followFiles READ followFiles WRITE setFollowFiles NOTIFY followFilesChanged)
    Q_PROPERTY(QList<int> counts READ counts NOTIFY updated)
    Q_PROPERTY(QString down READ down NOTIFY updated)
    Q_PROPERTY(QString up READ up NOTIFY updated)
    /** False while the torrents of the last time are being loaded. */
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

public:
    enum Action { ForceStart, Recheck, Reannounce, QueueTop, QueueUp, QueueDown, QueueBottom };
    Q_ENUM(Action)

    explicit Engine(QObject *parent = nullptr);

    TorrentModel *torrents() { return &m_model; }
    RowSelection *selection() { return &m_selection; }
    QVariantList categories() const { return m_categories; }
    QVariantList tags() const { return m_tags; }
    FileModel *files() { return &m_files; }
    bool followFiles() const { return m_followFiles; }
    void setFollowFiles(bool follow);
    QList<int> counts() const { return m_counts; }
    QString down() const;
    QString up() const;
    bool ready() const { return m_ready; }

    /**
     * Takes the path of a torrent file, a magnet link or an address. Problems are told by failed().
     * choose: do not download yet, but tell by chooseFiles() that the files can be chosen.
     */
    Q_INVOKABLE virtual void add(const QString &source, bool choose = false) = 0;
    Q_INVOKABLE void addFiles(const QList<QUrl> &files, bool choose = false);
    Q_INVOKABLE virtual void startSelected() = 0;
    Q_INVOKABLE virtual void stopSelected() = 0;
    Q_INVOKABLE virtual void removeSelected(bool withFiles) = 0;
    Q_INVOKABLE static QString localPath(const QUrl &file) { return QDir::toNativeSeparators(file.toLocalFile()); }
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

    /** Makes a category or changes its folder; returns what is wrong. */
    Q_INVOKABLE virtual QString putCategory(const QString &name, const QString &folder) = 0;
    Q_INVOKABLE virtual QString categoryFolder(const QString &name) const = 0;
    Q_INVOKABLE virtual void removeCategory(const QString &name) = 0;
    Q_INVOKABLE virtual QString addTag(const QString &name) = 0;
    Q_INVOKABLE virtual void removeTag(const QString &name) = 0;

    virtual bool isPaused() const = 0;
    virtual void setPaused(bool paused) = 0;
    virtual bool isSlow() const = 0;
    virtual void setSlow(bool slow) = 0;

    /** Everything about the torrent of a row, ready to be shown. */
    Q_INVOKABLE QVariantMap details(int row) const;
    /**
     * folder: for new torrents; downloadLimit, uploadLimit: KiB/s, 0 for none; slowDownload, slowUpload: the second pair; port; forwarding; dht; pex; lsd;
     * ratio: where seeding ends, 0 for never; active: downloads at a time, 0 for all.
     */
    Q_INVOKABLE virtual QVariantMap settings() const = 0;
    /** Returns what is wrong; then nothing has been changed. Empty when all is well. */
    Q_INVOKABLE QString change(const QVariantMap &settings);

signals:
    void updated();
    void readyChanged();
    void failed(const QString &what);
    void followFilesChanged();
    void groupsChanged();
    void modeChanged();
    void finished(const QString &name);
    /** The new torrent is the current one now, stopped, and waits. */
    void chooseFiles();

protected:
    /** Shows these torrents and speeds. */
    void show(const QList<Torrent> &torrents);
    void setReady();
    QList<int> selectedIds() const;
    void letChoose(int id);
    /** Those that exist, with or without torrents, in any order. */
    virtual QStringList categoryNames() const = 0;
    virtual QStringList tagNames() const = 0;
    /** hash or magnet */
    virtual QString textOf(int id, const QString &what) const = 0;
    /** The file or folder that holds what was downloaded. */
    virtual QString contentOf(int id) const = 0;
    virtual QList<TorrentFile> filesOf(int id) const = 0;
    virtual QList<TorrentFileState> fileStatesOf(int id) const = 0;
    virtual void setFilePriority(int id, const QList<int> &files, int priority) = 0;
    /** They have been looked at already, but for what only the engine can know. */
    virtual QString apply(const QVariantMap &settings) = 0;
    /** More lines for details(), pairs of a name and a text. */
    virtual QVariantList moreDetails(int id) const;

private:
    void refreshFiles();
    void countGroups(const QList<Torrent> &torrents);

    TorrentModel m_model;
    RowSelection m_selection {&m_model};
    QVariantList m_categories;
    QVariantList m_tags;
    FileModel m_files;
    int m_filesOf = 0;
    bool m_followFiles = false;
    QSet<int> m_choosing;
    QList<int> m_counts;
    qint64 m_down = 0;
    qint64 m_up = 0;
    bool m_ready = false;
};
