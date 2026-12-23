#pragma once

#include <QUrl>
#include <QVariantMap>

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
    Q_PROPERTY(QList<int> counts READ counts NOTIFY updated)
    Q_PROPERTY(QString down READ down NOTIFY updated)
    Q_PROPERTY(QString up READ up NOTIFY updated)
    /** False while the torrents of the last time are being loaded. */
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)

public:
    explicit Engine(QObject *parent = nullptr);

    TorrentModel *torrents() { return &m_model; }
    RowSelection *selection() { return &m_selection; }
    QList<int> counts() const { return m_counts; }
    QString down() const;
    QString up() const;
    bool ready() const { return m_ready; }

    /** Takes the path of a torrent file, a magnet link or an address. Problems are told by failed(). */
    Q_INVOKABLE virtual void add(const QString &source) = 0;
    Q_INVOKABLE void addFiles(const QList<QUrl> &files);
    Q_INVOKABLE virtual void startSelected() = 0;
    Q_INVOKABLE virtual void stopSelected() = 0;
    Q_INVOKABLE virtual void removeSelected(bool withFiles) = 0;
    /** Everything about the torrent of a row, ready to be shown. */
    Q_INVOKABLE QVariantMap details(int row) const;

signals:
    void updated();
    void readyChanged();
    void failed(const QString &what);

protected:
    /** Shows these torrents and speeds. */
    void show(const QList<Torrent> &torrents);
    void setReady();
    QList<int> selectedIds() const;
    /** More lines for details(), pairs of a name and a text. */
    virtual QVariantList moreDetails(int id) const;

private:
    TorrentModel m_model;
    RowSelection m_selection {&m_model};
    QList<int> m_counts;
    qint64 m_down = 0;
    qint64 m_up = 0;
    bool m_ready = false;
};
