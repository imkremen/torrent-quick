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

    void add(const QString &source) override;
    void startSelected() override;
    void stopSelected() override;
    void removeSelected(bool withFiles) override;

public slots:
    /** One second of life. */
    void tick();

private:
    Torrent make();
    void changeSelected(const std::function<void (Torrent &)> &change);

    QRandomGenerator m_random {42}; // the same torrents every time
    QList<Torrent> m_all;
    int m_nextId = 1;
    QTimer m_timer;
};
