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

    // Seconds since 1970 in dates, 0 for never; limits are 0 when there is none.
    int seedsAll = -1; // also those we are not connected with; -1: not known
    int peersAll = -1;
    int queue = 0; // from 1 on
    double popularity = 0;
    qint64 created = 0;
    qint64 finished = 0;
    QString tracker;
    QStringList trackers; // names of their computers
    /** Any of these together. */
    enum Trouble { TrackerError = 1, TrackerUnreachable = 2, TrackerWarning = 4 };
    int trackerTrouble = 0;
    qint64 downLimit = 0;
    qint64 upLimit = 0;
    qint64 downloaded = 0;
    qint64 uploaded = 0;
    qint64 sessionDown = 0;
    qint64 sessionUp = 0;
    qint64 remaining = 0;
    qint64 timeActive = 0;
    QString folder;
    QString unfinishedFolder;
    qint64 have = 0;
    double ratioLimit = -1; // -1: none
    qint64 seenComplete = 0;
    qint64 sinceActivity = -1; // seconds, -1 for never
    qint64 totalSize = 0;
    double availability = -1; // -1: not known
    QString hashV1;
    QString hashV2;
    qint64 reannounce = 0;
    bool isPrivate = false;

    bool operator==(const Torrent &) const = default;
};
