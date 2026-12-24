#include "takeover.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "base/bittorrent/bencoderesumedatastorage.h"
#include "base/bittorrent/dbresumedatastorage.h"
#include "base/exceptions.h"
#include "base/logger.h"
#include "base/profile.h"
#include "base/settingsstorage.h"

using namespace Qt::Literals;

namespace
{
    const QString storageKey = u"BitTorrent/Session/ResumeDataStorageType"_s;

    struct Places
    {
        QString config;
        QString data;
        QString settings;

        bool database() const
        {
            return QFile::exists(data + u"/torrents.db"_s) && QSettings(settings, QSettings::IniFormat).value(storageKey).toString() == u"SQLite";
        }
    };

    Places placesOf(const QString &folder)
    {
        Places places;
        if (folder.isEmpty())
        {
            const auto usual = [](const QStandardPaths::StandardLocation location) { return QStandardPaths::writableLocation(location) + u"/qBittorrent"_s; };
#ifdef Q_OS_WIN
            // Without the name of a program these are the folders above ours.
            places.config = QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA")) + u"/qBittorrent"_s;
#else
            places.config = usual(QStandardPaths::GenericConfigLocation);
#endif
#ifdef Q_OS_MACOS
            places.config = QDir::homePath() + u"/.config/qBittorrent"_s;
#endif
            places.data = usual(QStandardPaths::GenericDataLocation);
        }
        else
        {
            QString inside = folder;
            for (const QString &one : {folder + u"/profile/qBittorrent"_s, folder + u"/qBittorrent"_s})
            {
                if (QDir(one + u"/config"_s).exists())
                    inside = one;
            }
            places.config = inside + u"/config"_s;
            places.data = inside + u"/data"_s;
        }
        places.settings = places.config + u"/qBittorrent.conf"_s;
        if (!QFile::exists(places.settings))
            places.settings = places.config + u"/qBittorrent.ini"_s;
        return places;
    }

    QJsonObject read(const QString &path)
    {
        QFile file {path};
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
    }

    bool write(const QString &path, const QJsonObject &object)
    {
        QDir().mkpath(QFileInfo(path).path());
        QSaveFile file {path};
        return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(object).toJson()) > 0 && file.commit();
    }

    /** What is here already stays as it is. */
    void merge(const QString &from, const QString &to)
    {
        const QJsonObject theirs = read(from);
        QJsonObject ours = read(to);
        for (auto one = theirs.begin(); one != theirs.end(); ++one)
        {
            if (!ours.contains(one.key()))
                ours.insert(one.key(), one.value());
        }
        if (!theirs.isEmpty())
            write(to, ours);
    }

    QString notePath()
    {
        return specialFolderLocation(SpecialFolder::Config).data() + u"/takeover.json"_s;
    }

    void takeTorrents(const Places &places, const bool start)
    {
        // Opening them may already change them, so it is done with a copy.
        const QTemporaryDir copy;
        const bool database = places.database();
        const QDir theirs {database ? places.data : places.data + u"/BT_backup"_s};
        const QStringList files = theirs.entryList(database ? QStringList {u"torrents.db*"_s} : QStringList {u"*.fastresume"_s, u"*.torrent"_s, u"queue"_s}, QDir::Files);
        for (const QString &file : files)
        {
            if (!QFile::copy(theirs.filePath(file), copy.filePath(file)))
                LogMsg(QCoreApplication::translate("TakeOver", "Could not read %1").arg(theirs.filePath(file)), Log::WARNING);
        }

        const auto open = [](const QString &data, const bool database, const QString &folder) -> std::unique_ptr<BitTorrent::ResumeDataStorage>
        {
            if (database)
                return std::make_unique<BitTorrent::DBResumeDataStorage>(Path(data + u"/torrents.db"_s));
            return std::make_unique<BitTorrent::BencodeResumeDataStorage>(Path(data + folder));
        };
        QList<std::pair<BitTorrent::TorrentID, BitTorrent::LoadTorrentParams>> all;
        {
            const auto from = open(copy.path(), database, {});
            for (const BitTorrent::TorrentID &id : from->registeredTorrents())
            {
                if (const auto loaded = from->load(id))
                    all.append({id, *loaded});
                else
                    LogMsg(QCoreApplication::translate("TakeOver", "Could not take the torrent %1: %2").arg(id.toString(), loaded.error()), Log::WARNING);
            }
        }
        // The two kinds of storage of the engine share one connection, so ours comes after theirs is closed.
        const auto to = open(specialFolderLocation(SpecialFolder::Data).data(), SettingsStorage::instance()->loadValue<QString>(storageKey) == u"SQLite", u"/BT_backup"_s);
        QList<BitTorrent::TorrentID> queue = to->registeredTorrents();
        int taken = 0;
        for (auto &[id, params] : all)
        {
            if (queue.contains(id))
                continue;
            if (!start)
                params.stopped = true;
            to->store(id, params);
            queue.append(id);
            ++taken;
        }
        to->storeQueue(queue);
        LogMsg(QCoreApplication::translate("TakeOver", "Taken over from qBittorrent: %1 torrent(s)").arg(taken));
    }

    void takeSettings(const Places &places)
    {
        const QSettings theirs {places.settings, QSettings::IniFormat};
        for (const QString &key : theirs.allKeys())
        {
            // Not the look of its window, nor who may come in from outside, nor how the torrents are stored.
            const bool wanted = (key.startsWith(u"BitTorrent/") || key.startsWith(u"Core/") || key.startsWith(u"Network/") || key.startsWith(u"RSS/") || key.startsWith(u"Preferences/"))
                && !key.startsWith(u"Preferences/WebUI/") && !key.startsWith(u"Preferences/General/") && key != storageKey;
            if (wanted)
                SettingsStorage::instance()->storeValue(key, theirs.value(key));
        }
    }
}

QVariantMap TakeOver::find(const QString &folder)
{
    const Places places = placesOf(folder);
    const auto torrents = places.database() ? -1 : QDir(places.data + u"/BT_backup"_s).entryList({u"*.fastresume"_s}, QDir::Files).size();
    const bool settings = QFile::exists(places.settings);
    if (torrents == 0 && !settings)
        return {};
    return {{u"folder"_s, QDir::toNativeSeparators(places.config)}, {u"torrents"_s, torrents}, {u"categories"_s, read(places.config + u"/categories.json"_s).size()}
        , {u"feeds"_s, read(places.config + u"/rss/feeds.json"_s).size()}, {u"rules"_s, read(places.config + u"/rss/download_rules.json"_s).size()}, {u"settings"_s, settings}};
}

bool TakeOver::ask(const QVariantMap &wanted)
{
    return write(notePath(), QJsonObject::fromVariantMap(wanted));
}

QString TakeOver::carryOut()
{
    const QJsonObject wanted = read(notePath());
    if (wanted.isEmpty())
        return {};
    // Gone before it begins: if it fails, it does not fail at every start.
    QFile::remove(notePath());
    try
    {
        const Places places = placesOf(wanted.value(u"from"_s).toString());
        const QString config = specialFolderLocation(SpecialFolder::Config).data();
        if (wanted.value(u"settings"_s).toBool())
            takeSettings(places);
        if (wanted.value(u"categories"_s).toBool())
            merge(places.config + u"/categories.json"_s, config + u"/categories.json"_s);
        if (wanted.value(u"feeds"_s).toBool())
            merge(places.config + u"/rss/feeds.json"_s, config + u"/rss/feeds.json"_s);
        if (wanted.value(u"rules"_s).toBool())
            merge(places.config + u"/rss/download_rules.json"_s, config + u"/rss/download_rules.json"_s);
        if (wanted.value(u"torrents"_s).toBool())
            takeTorrents(places, wanted.value(u"start"_s).toBool());
    }
    catch (const Exception &problem)
    {
        LogMsg(problem.message(), Log::CRITICAL);
        return problem.message();
    }
    return {};
}
