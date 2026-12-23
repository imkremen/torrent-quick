#pragma once

#include <QRandomGenerator>
#include <QTimer>
#include <QVariantMap>

#include "rowselection.h"
#include "torrentmodel.h"

/**
 * An engine that only pretends, with as many torrents as asked for.
 * The real one takes its place later and offers the same to the window.
 */
class Demo final : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Engine)
    QML_UNCREATABLE("Made at the start")
    Q_PROPERTY(TorrentModel *torrents READ torrents CONSTANT)
    Q_PROPERTY(RowSelection *selection READ selection CONSTANT)
    Q_PROPERTY(QList<int> counts READ counts NOTIFY updated)
    Q_PROPERTY(QString down READ down NOTIFY updated)
    Q_PROPERTY(QString up READ up NOTIFY updated)

public:
    explicit Demo(int count, QObject *parent = nullptr);

    TorrentModel *torrents() { return &m_model; }
    RowSelection *selection() { return &m_selection; }
    QList<int> counts() const { return m_counts; }
    QString down() const;
    QString up() const;

    Q_INVOKABLE void add();
    Q_INVOKABLE void startSelected();
    Q_INVOKABLE void stopSelected();
    Q_INVOKABLE void removeSelected();
    /** Everything about the torrent of a row, ready to be shown. */
    Q_INVOKABLE QVariantMap details(int row) const;

public slots:
    /** One second of life. */
    void tick();

signals:
    void updated();

private:
    Torrent make();
    void changeSelected(const std::function<void (Torrent &)> &change);
    void publish();

    QRandomGenerator m_random {42}; // the same torrents every time, for pictures and tests
    QList<Torrent> m_all;
    int m_nextId = 1;
    TorrentModel m_model;
    RowSelection m_selection {&m_model};
    QList<int> m_counts;
    qint64 m_down = 0;
    qint64 m_up = 0;
    QTimer m_timer;
};
