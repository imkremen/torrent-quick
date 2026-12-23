#pragma once

#include <QVariantMap>

#include "base/bittorrent/addtorrentparams.h"

/** How a torrent is added, for the window and for the engine. What is missing in the map means: as usual. */
BitTorrent::AddTorrentParams paramsOf(const QVariantMap &options);
QVariantMap optionsOf(const BitTorrent::AddTorrentParams &params);
QString wrongFolder(const QVariantMap &options);
