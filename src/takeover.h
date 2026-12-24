#pragma once

#include <QVariantMap>

/** Brings torrents and settings of an installed qBittorrent here. Its own files are only read, never changed. */
namespace TakeOver
{
    /**
     * What is there: "folder", "torrents" (-1 when they are in a database, whose number nobody has counted), "categories", "feeds", "rules", "settings".
     * folder: a portable one; empty means the usual places. Empty when nothing is found.
     */
    QVariantMap find(const QString &folder);
    /** Notes what is wanted, by the names of above and "start"; it is done at the next start, before the engine opens its files. */
    bool ask(const QVariantMap &wanted);
    /** To be called between the settings and the session. Returns what went wrong. */
    QString carryOut();
}
