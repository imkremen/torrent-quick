#pragma once

#include "base/addtorrentmanager.h"
#include "base/bittorrent/addtorrentparams.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/torrentfileguard.h"

/** Can also add what was looked at before. */
class Adder final : public AddTorrentManager
{
public:
    using AddTorrentManager::AddTorrentManager;

    void addKnown(const QString &source, const BitTorrent::TorrentDescriptor &torrent, const BitTorrent::AddTorrentParams &params, const std::shared_ptr<TorrentFileGuard> &guard)
    {
        if (BitTorrent::Torrent *known = btSession()->findTorrent(torrent.infoHash()))
        {
            if (guard)
                guard->setAutoRemove(false);
            handleDuplicateTorrent(source, torrent, known);
            return;
        }
        if (guard)
            setTorrentFileGuard(source, guard);
        addTorrentToSession(source, torrent, params);
    }
};
