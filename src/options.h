#pragma once

#include <QVariantMap>

#include "base/bittorrent/addtorrentparams.h"
#include "base/bittorrent/downloadpriority.h"

/**
 * The words of the window for what the engine numbers. The numbers belong to the engine, and a later one may count otherwise;
 * nothing outside of this knows them.
 */
namespace Words
{
    QString of(BitTorrent::Torrent::StopCondition condition);
    QString of(BitTorrent::TorrentContentLayout layout);
    QString of(BitTorrent::ShareLimitsMode mode);
    QString of(BitTorrent::ShareLimitAction action);
    /** An unknown word leaves the value as it is. */
    void read(const QString &word, BitTorrent::Torrent::StopCondition &condition);
    void read(const QString &word, BitTorrent::TorrentContentLayout &layout);
    void read(const QString &word, BitTorrent::ShareLimitsMode &mode);
    void read(const QString &word, BitTorrent::ShareLimitAction &action);

    /** One of FileModel::Priority. */
    int of(BitTorrent::DownloadPriority priority);
    BitTorrent::DownloadPriority priority(int one);
}

/** How a torrent is added, for the window and for the engine: see Adding::addLooked(). What is missing in the map means: as usual. */
BitTorrent::AddTorrentParams paramsOf(const QVariantMap &options);
QVariantMap optionsOf(const BitTorrent::AddTorrentParams &params);
BitTorrent::ShareLimits limitsOf(const QVariantMap &map);
QVariantMap mapOf(const BitTorrent::ShareLimits &limits);
