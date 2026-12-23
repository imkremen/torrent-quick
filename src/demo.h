#pragma once

#include <functional>

#include <QRandomGenerator>
#include <QTimer>

#include "engine.h"

/** An engine that only pretends, with as many torrents as asked for: for pictures, tests and measuring. */
class Demo final : public Engine
{
    Q_OBJECT

public:
    explicit Demo(int count, QObject *parent = nullptr);

    void add(const QString &source, bool choose = false) override;
    void startSelected() override;
    void stopSelected() override;
    void removeSelected(bool withFiles) override;
    QVariantMap settings() const override { return m_settings; }

public slots:
    /** One second of life. */
    void tick();

protected:
    QList<TorrentFile> filesOf(int id) const override;
    QList<TorrentFileState> fileStatesOf(int id) const override;
    void setFilePriority(int id, const QList<int> &files, int priority) override;
    QString apply(const QVariantMap &settings) override;

private:
    Torrent make();
    void changeSelected(const std::function<void (Torrent &)> &change);

    QRandomGenerator m_random {42}; // the same torrents every time
    QList<Torrent> m_all;
    int m_nextId = 1;
    QHash<int, QHash<int, int>> m_priorities; // by torrent, then by file; only what is not normal
    QVariantMap m_settings;
    QTimer m_timer;
};
