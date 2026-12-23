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
    /** The files of the current torrent, as long as they are followed. */
    Q_PROPERTY(FileModel *files READ files CONSTANT)
    Q_PROPERTY(bool followFiles READ followFiles WRITE setFollowFiles NOTIFY followFilesChanged)
    Q_PROPERTY(QList<int> counts READ counts NOTIFY updated)
    Q_PROPERTY(QString down READ down NOTIFY updated)
    Q_PROPERTY(QString up READ up NOTIFY updated)
    /** False while the torrents of the last time are being loaded. */
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

public:
    explicit Engine(QObject *parent = nullptr);

    TorrentModel *torrents() { return &m_model; }
    RowSelection *selection() { return &m_selection; }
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
    /** Everything about the torrent of a row, ready to be shown. */
    Q_INVOKABLE QVariantMap details(int row) const;
    /**
     * folder: for new torrents; downloadLimit, uploadLimit: KiB/s, 0 for none; port; forwarding; dht; pex; lsd;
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
    /** The new torrent is the current one now, stopped, and waits. */
    void chooseFiles();

protected:
    /** Shows these torrents and speeds. */
    void show(const QList<Torrent> &torrents);
    void setReady();
    QList<int> selectedIds() const;
    void letChoose(int id);
    virtual QList<TorrentFile> filesOf(int id) const = 0;
    virtual QList<TorrentFileState> fileStatesOf(int id) const = 0;
    virtual void setFilePriority(int id, const QList<int> &files, int priority) = 0;
    /** They have been looked at already, but for what only the engine can know. */
    virtual QString apply(const QVariantMap &settings) = 0;
    /** More lines for details(), pairs of a name and a text. */
    virtual QVariantList moreDetails(int id) const;

private:
    void refreshFiles();

    TorrentModel m_model;
    RowSelection m_selection {&m_model};
    FileModel m_files;
    int m_filesOf = 0;
    bool m_followFiles = false;
    QSet<int> m_choosing;
    QList<int> m_counts;
    qint64 m_down = 0;
    qint64 m_up = 0;
    bool m_ready = false;
};
