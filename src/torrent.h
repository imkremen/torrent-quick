#pragma once

#include <QStringList>
#include <QtQmlIntegration>

/** What the list shows of one torrent. An engine fills it; the window knows nothing else about engines. */
struct Torrent
{
    Q_GADGET
    QML_VALUE_TYPE(torrent)

public:
    enum class State { Downloading, Seeding, Completed, Stopped, Queued, Stalled, Checking, Error, Metadata, Moving };
    Q_ENUM(State)

    int id = 0;
    QString name;
    QString category;
    QStringList tags;
    State state = State::Queued;
    qint64 size = 0;
    double progress = 0;
    qint64 down = 0;
    qint64 up = 0;
    int seeds = 0;
    int peers = 0;
    double ratio = 0;
    qint64 added = 0;

    bool operator==(const Torrent &) const = default;
};
