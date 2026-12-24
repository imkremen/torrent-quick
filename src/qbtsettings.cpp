// The part of QbtEngine for settings: all that qBittorrent can be told, as one list.

#include "qbtengine.h"

#include <algorithm>

#include <QDesktopServices>
#include <QDir>
#include <QLocale>
#include <QHostAddress>
#include <QNetworkCookie>
#include <QNetworkInterface>
#include <QTemporaryFile>
#include <QTime>

#include "base/bittorrent/session.h"
#include "base/bittorrent/sharelimits.h"
#include "base/net/downloadmanager.h"
#include "base/net/portforwarder.h"
#include "base/net/proxyconfigurationmanager.h"
#include "base/net/smtpencryptiontype.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/rss/rss_autodownloader.h"
#include "base/rss/rss_session.h"
#include "base/settingsstorage.h"
#include "base/torrentfileguard.h"
#include "base/utils/apikey.h"
#include "base/utils/net.h"
#include "base/utils/password.h"
#include "host.h"
#include "options.h"

using namespace Qt::Literals;
using Kind = Setting::Kind;

namespace
{
    constexpr double most = std::numeric_limits<int>::max();

    /** Collects the lines, page by page. */
    class List
    {
    public:
        void page(const QString &name) { m_page = name; m_group.clear(); }
        void group(const QString &name, const QString &needs = {}) { m_group = name; m_needs = needs; }

        Setting &add(const Kind kind, const QString &key, const QString &name, std::function<QVariant ()> get, std::function<void (const QVariant &)> set)
        {
            Setting &setting = m_all.emplaceBack();
            setting.key = key;
            setting.page = m_page;
            setting.group = m_group;
            setting.name = name;
            setting.kind = kind;
            setting.needs = m_needs;
            setting.get = std::move(get);
            setting.set = std::move(set);
            return setting;
        }

        template <typename T, typename Get, typename Set>
        Setting &flag(T *of, const QString &key, const QString &name, Get get, Set set)
        {
            return add(Kind::Switch, key, name, [=] { return QVariant((of->*get)()); }, [=](const QVariant &value) { (of->*set)(value.toBool()); });
        }

        // What the engine keeps is a number of units: KiB, minutes and the like.
        template <typename T, typename Get, typename Set>
        Setting &number(T *of, const QString &key, const QString &name, const double least, const double greatest, const QString &hint, Get get, Set set, const int unit = 1)
        {
            Setting &setting = add(Kind::Number, key, name, [=] { return QVariant(qlonglong((of->*get)() / unit)); }
                , [=](const QVariant &value) { (of->*set)(static_cast<std::remove_cvref_t<decltype((of->*get)())>>(value.toLongLong() * unit)); });
            setting.least = least;
            setting.most = greatest;
            setting.hint = hint;
            return setting;
        }

        // An empty field stands for no limit at all.
        template <typename T, typename Get, typename Set>
        Setting &limit(T *of, const QString &key, const QString &name, const double least, const QString &hint, Get get, Set set)
        {
            Setting &setting = add(Kind::Number, key, name, [=] { const int value = (of->*get)(); return QVariant(value > 0 ? value : -1); }
                , [=](const QVariant &value) { (of->*set)(value.toInt()); });
            setting.least = least;
            setting.most = most;
            setting.hint = hint;
            setting.optional = true;
            return setting;
        }

        template <typename T, typename Get, typename Set>
        Setting &text(T *of, const QString &key, const QString &name, const QString &hint, Get get, Set set, const Kind kind = Kind::Text)
        {
            Setting &setting = add(kind, key, name, [=] { return QVariant((of->*get)()); }, [=](const QVariant &value) { (of->*set)(kind == Kind::Lines ? value.toString() : value.toString().trimmed()); });
            setting.hint = hint;
            return setting;
        }

        template <typename T, typename Get, typename Set>
        Setting &path(T *of, const QString &key, const QString &name, const Kind kind, Get get, Set set)
        {
            return add(kind, key, name, [=] { return QVariant((of->*get)().toString()); }, [=](const QVariant &value) { (of->*set)(Path(value.toString().trimmed())); });
        }

        template <typename T, typename Get, typename Set>
        Setting &choice(T *of, const QString &key, const QString &name, const QList<std::pair<int, QString>> &choices, Get get, Set set)
        {
            using Value = std::remove_cvref_t<decltype((of->*get)())>;
            Setting &setting = add(Kind::Choice, key, name, [=] { return QVariant(static_cast<int>((of->*get)())); }, [=](const QVariant &value) { (of->*set)(static_cast<Value>(value.toInt())); });
            for (const auto &[value, text] : choices)
                setting.choices.append(QVariantMap {{u"value"_s, value}, {u"text"_s, text}});
            return setting;
        }

        // For what the engine numbers and we have words for.
        template <typename T, typename Get, typename Set>
        Setting &word(T *of, const QString &key, const QString &name, const QList<std::pair<QString, QString>> &choices, Get get, Set set)
        {
            Setting &setting = add(Kind::Choice, key, name, [=] { return QVariant(Words::of((of->*get)())); }, [=](const QVariant &given)
            {
                auto value = (of->*get)();
                Words::read(given.toString(), value);
                (of->*set)(value);
            });
            for (const auto &[value, text] : choices)
                setting.choices.append(QVariantMap {{u"value"_s, value}, {u"text"_s, text}});
            return setting;
        }

        QList<Setting> take() { return std::move(m_all); }

    private:
        QString m_page;
        QString m_group;
        QString m_needs;
        QList<Setting> m_all;
    };

    // The way of the old Netscape file, which browsers and their extensions can write.
    QString cookieLines(const QList<QNetworkCookie> &cookies)
    {
        QStringList lines;
        for (const QNetworkCookie &cookie : cookies)
        {
            const bool below = cookie.domain().startsWith(u'.');
            lines.append(QStringList {cookie.domain(), below ? u"TRUE"_s : u"FALSE"_s, cookie.path().isEmpty() ? u"/"_s : cookie.path(), cookie.isSecure() ? u"TRUE"_s : u"FALSE"_s
                , QString::number(cookie.isSessionCookie() ? 0 : cookie.expirationDate().toSecsSinceEpoch()), QString::fromUtf8(cookie.name()), QString::fromUtf8(cookie.value())}.join(u'\t'));
        }
        return lines.join(u'\n');
    }

    QList<QNetworkCookie> cookiesOf(const QString &text, bool *sound = nullptr)
    {
        QList<QNetworkCookie> cookies;
        for (const QString &line : text.split(u'\n', Qt::SkipEmptyParts))
        {
            if (line.trimmed().isEmpty() || line.startsWith(u"# "))
                continue;
            const QStringList parts = line.split(u'\t');
            if (parts.size() != 7)
            {
                if (sound)
                    *sound = false;
                continue;
            }
            QNetworkCookie cookie {parts.at(5).toUtf8(), parts.at(6).trimmed().toUtf8()};
            cookie.setDomain(parts.at(0).trimmed());
            cookie.setPath(parts.at(2));
            cookie.setSecure(parts.at(3) == u"TRUE");
            if (const qint64 until = parts.at(4).toLongLong(); until > 0)
                cookie.setExpirationDate(QDateTime::fromSecsSinceEpoch(until));
            cookies.append(cookie);
        }
        return cookies;
    }

    QString subnets()
    {
        QStringList lines;
        for (const Utils::Net::Subnet &subnet : Preferences::instance()->getWebUIAuthSubnetWhitelist())
            lines.append(Utils::Net::subnetToString(subnet));
        return lines.join(u'\n');
    }

    QStringList linesOf(const QString &text)
    {
        QStringList lines;
        for (const QString &line : text.split(u'\n'))
        {
            if (const QString trimmed = line.trimmed(); !trimmed.isEmpty())
                lines.append(trimmed);
        }
        return lines;
    }
}

QList<Setting> QbtEngine::settingList() const
{
    auto *session = BitTorrent::Session::instance();
    auto *preferences = Preferences::instance();
    auto *forwarder = Net::PortForwarder::instance();
    auto *proxies = Net::ProxyConfigurationManager::instance();
    auto *host = m_host;
    using BitTorrent::Session;
    List list;

    const auto shares = [session](const auto field)
    {
        using Field = std::remove_cvref_t<decltype(std::declval<BitTorrent::ShareLimits>().*field)>;
        return std::pair {std::function([=] { const auto value = session->shareLimits().*field; if constexpr (std::is_enum_v<Field>) return QVariant(Words::of(value)); else return QVariant(value); })
            , std::function([=](const QVariant &value)
            {
                BitTorrent::ShareLimits limits = session->shareLimits();
                if constexpr (std::is_enum_v<Field>)
                    Words::read(value.toString(), limits.*field);
                else
                    limits.*field = static_cast<Field>(value.toDouble());
                session->setShareLimits(limits);
            })};
    };
    const auto proxy = [proxies](const auto field)
    {
        using Field = std::remove_cvref_t<decltype(std::declval<Net::ProxyConfiguration>().*field)>;
        return std::pair {std::function([=] { const auto value = proxies->proxyConfiguration().*field; if constexpr (std::is_enum_v<Field>) return QVariant(int(value)); else return QVariant(value); })
            , std::function([=](const QVariant &value)
            {
                Net::ProxyConfiguration configuration = proxies->proxyConfiguration();
                if constexpr (std::is_enum_v<Field>)
                    configuration.*field = static_cast<Field>(value.toInt());
                else
                    configuration.*field = value.value<Field>();
                proxies->setProxyConfiguration(configuration);
            })};
    };
    const auto choicesOf = [](const QList<std::pair<QVariant, QString>> &pairs)
    {
        QVariantList result;
        for (const auto &[value, text] : pairs)
            result.append(QVariantMap {{u"value"_s, value}, {u"text"_s, text}});
        return result;
    };

    const QString speed = tr("KiB/s; 0 means no limit");
    const QString none = tr("empty means no limit");
    const QString restart = tr("After the next start");

    list.page(tr("Downloads"));
    list.group(tr("Where files go"));
    list.path(session, u"folder"_s, tr("Folder for new torrents"), Kind::Folder, &Session::savePath, &Session::setSavePath);
    list.flag(session, u"unfinished"_s, tr("Keep unfinished torrents in another folder"), &Session::isDownloadPathEnabled, &Session::setDownloadPathEnabled);
    list.path(session, u"unfinishedFolder"_s, tr("Folder until finished"), Kind::Folder, &Session::downloadPath, &Session::setDownloadPath).needs = u"unfinished"_s;
    list.add(Kind::Switch, u"managed"_s, tr("Let the category decide on the folder"), [=] { return !session->isAutoTMMDisabledByDefault(); }, [=](const QVariant &value) { session->setAutoTMMDisabledByDefault(!value.toBool()); });
    list.flag(session, u"categoryPaths"_s, tr("Look at the folders of categories also when the folder is chosen by hand"), &Session::useCategoryPathsInManualMode, &Session::setUseCategoryPathsInManualMode);
    const auto follow = [&](const QString &key, const QString &name, bool (Session::*get)() const, void (Session::*set)(bool))
    {
        list.add(Kind::Choice, key, name, [=] { return (session->*get)(); }, [=](const QVariant &value) { (session->*set)(value.toBool()); }).choices
            = choicesOf({{false, tr("the files move too")}, {true, tr("the torrent is on its own from then on")}});
    };
    follow(u"onNewCategory"_s, tr("When a torrent gets another category"), &Session::isDisableAutoTMMWhenCategoryChanged, &Session::setDisableAutoTMMWhenCategoryChanged);
    follow(u"onNewFolder"_s, tr("When the folder for new torrents changes"), &Session::isDisableAutoTMMWhenDefaultSavePathChanged, &Session::setDisableAutoTMMWhenDefaultSavePathChanged);
    follow(u"onNewCategoryFolder"_s, tr("When the folder of a category changes"), &Session::isDisableAutoTMMWhenCategorySavePathChanged, &Session::setDisableAutoTMMWhenCategorySavePathChanged);
    list.group(tr("New torrents"));
    list.add(Kind::Switch, u"start"_s, tr("Start them at once"), [=] { return !session->isAddTorrentStopped(); }, [=](const QVariant &value) { session->setAddTorrentStopped(!value.toBool()); });
    list.word(session, u"stopAt"_s, tr("Stop them again"), {{u"never"_s, tr("never")}, {u"known"_s, tr("when the files are known")}, {u"checked"_s, tr("when the files are checked")}}, &Session::torrentStopCondition, &Session::setTorrentStopCondition).needs = u"start"_s;
    list.flag(session, u"top"_s, tr("Put them first in the queue"), &Session::isAddTorrentToQueueTop, &Session::setAddTorrentToQueueTop);
    list.word(session, u"layout"_s, tr("Folder of a torrent"), {{u"asIs"_s, tr("as the torrent has it")}, {u"always"_s, tr("always make one")}, {u"never"_s, tr("never make one")}}, &Session::torrentContentLayout, &Session::setTorrentContentLayout);
    list.flag(session, u"mergeTrackers"_s, tr("Add the trackers of a torrent that is here already"), &Session::isMergeTrackersEnabled, &Session::setMergeTrackersEnabled);
    list.flag(preferences, u"recursive"_s, tr("Offer to add torrent files that a finished torrent holds"), &Preferences::isRecursiveDownloadEnabled, &Preferences::setRecursiveDownloadEnabled);
    list.add(Kind::Choice, u"deleteFile"_s, tr("Torrent files that were opened"), [] { return int(TorrentFileGuard::autoDeleteMode()); }
        , [](const QVariant &value) { TorrentFileGuard::setAutoDeleteMode(static_cast<TorrentFileGuard::AutoDeleteMode>(value.toInt())); }).choices
        = choicesOf({{int(TorrentFileGuard::Never), tr("stay")}, {int(TorrentFileGuard::IfAdded), tr("are deleted when added")}, {int(TorrentFileGuard::Always), tr("are deleted, added or not")}});
    list.group(tr("Files"));
    list.flag(session, u"preallocate"_s, tr("Take all the room on the disk at the beginning"), &Session::isPreallocationEnabled, &Session::setPreallocationEnabled);
    list.flag(session, u"extension"_s, tr("Name unfinished files with .!qB at the end"), &Session::isAppendExtensionEnabled, &Session::setAppendExtensionEnabled);
    list.flag(session, u"unwanted"_s, tr("Keep parts of files that are not wanted in a folder \".unwanted\""), &Session::isUnwantedFolderEnabled, &Session::setUnwantedFolderEnabled);
    list.flag(session, u"exclude"_s, tr("Never download files with certain names"), &Session::isExcludedFileNamesEnabled, &Session::setExcludedFileNamesEnabled);
    auto &excluded = list.add(Kind::Lines, u"excluded"_s, tr("Names of files not to download"), [=] { return session->excludedFileNames().join(u'\n'); }, [=](const QVariant &value) { session->setExcludedFileNames(linesOf(value.toString())); });
    excluded.hint = tr("One on a line; * and ? stand for any characters");
    excluded.needs = u"exclude"_s;
    list.choice(session, u"removing"_s, tr("Files that are removed with their torrent"), {{0, tr("are deleted for good")}, {1, tr("go to the trash where there is one")}}, &Session::torrentContentRemoveOption, &Session::setTorrentContentRemoveOption);
    list.group(tr("Copies of torrent files"));
    list.flag(session, u"backup"_s, tr("Keep a copy of every torrent file"), &Session::isTorrentFileBackupEnabled, &Session::setTorrentFileBackupEnabled);
    list.path(session, u"backupFolder"_s, tr("Folder for copies"), Kind::Folder, &Session::torrentBackupDirectory, &Session::setTorrentBackupDirectory).needs = u"backup"_s;
    list.flag(session, u"finishedBackup"_s, tr("Keep a copy when a torrent is finished"), &Session::isFinishedTorrentBackupDirectoryEnabled, &Session::setFinishedTorrentBackupDirectoryEnabled);
    list.path(session, u"finishedBackupFolder"_s, tr("Folder for copies of finished ones"), Kind::Folder, &Session::finishedTorrentBackupDirectory, &Session::setFinishedTorrentBackupDirectory).needs = u"finishedBackup"_s;
    list.flag(session, u"removeBackup"_s, tr("Remove the copy together with the torrent"), &Session::removeTorrentFileBackup, &Session::setRemoveTorrentFileBackup);

    list.page(tr("Speed"));
    list.group(tr("Limits"));
    list.number(session, u"downloadLimit"_s, tr("Download, at most"), 0, 2'000'000, speed, &Session::globalDownloadSpeedLimit, &Session::setGlobalDownloadSpeedLimit, 1024);
    list.number(session, u"uploadLimit"_s, tr("Upload, at most"), 0, 2'000'000, speed, &Session::globalUploadSpeedLimit, &Session::setGlobalUploadSpeedLimit, 1024);
    list.group(tr("The other limits, turned on at the foot of the window or in the tray"));
    list.number(session, u"slowDownload"_s, tr("The other download limit"), 0, 2'000'000, speed, &Session::altGlobalDownloadSpeedLimit, &Session::setAltGlobalDownloadSpeedLimit, 1024);
    list.number(session, u"slowUpload"_s, tr("The other upload limit"), 0, 2'000'000, speed, &Session::altGlobalUploadSpeedLimit, &Session::setAltGlobalUploadSpeedLimit, 1024);
    list.flag(session, u"schedule"_s, tr("Turn them on by the clock"), &Session::isBandwidthSchedulerEnabled, &Session::setBandwidthSchedulerEnabled);
    const auto time = [&](const QString &key, const QString &name, QTime (Preferences::*get)() const, auto set)
    {
        list.add(Kind::Time, key, name, [=] { return (preferences->*get)().toString(u"HH:mm"_s); }, [=](const QVariant &value) { (preferences->*set)(QTime::fromString(value.toString(), u"H:mm"_s)); }).needs = u"schedule"_s;
    };
    time(u"scheduleFrom"_s, tr("From"), &Preferences::getSchedulerStartTime, &Preferences::setSchedulerStartTime);
    time(u"scheduleTo"_s, tr("To"), &Preferences::getSchedulerEndTime, &Preferences::setSchedulerEndTime);
    QList<std::pair<int, QString>> days {{0, tr("every day")}, {1, tr("Monday to Friday")}, {2, tr("on weekends")}};
    for (int day = 1; day <= 7; ++day)
        days.append({day + 2, QLocale().standaloneDayName(day)});
    list.choice(preferences, u"scheduleDays"_s, tr("Days"), days, &Preferences::getSchedulerDays, &Preferences::setSchedulerDays).needs = u"schedule"_s;
    list.group(tr("What the limits hold for"));
    list.flag(session, u"limitUtp"_s, tr("Connections by µTP"), &Session::isUTPRateLimited, &Session::setUTPRateLimited);
    list.flag(session, u"limitOverhead"_s, tr("What the connections themselves need"), &Session::includeOverheadInLimits, &Session::setIncludeOverheadInLimits);
    list.add(Kind::Switch, u"limitLocal"_s, tr("Peers in the local network"), [=] { return !session->ignoreLimitsOnLAN(); }, [=](const QVariant &value) { session->setIgnoreLimitsOnLAN(!value.toBool()); });

    list.page(tr("Queue and seeding"));
    list.group(tr("Queue"));
    list.flag(session, u"queueing"_s, tr("Torrents wait for each other"), &Session::isQueueingSystemEnabled, &Session::setQueueingSystemEnabled);
    list.group(tr("Queue"), u"queueing"_s);
    list.limit(session, u"activeDownloads"_s, tr("Downloads at a time"), 0, none, &Session::maxActiveDownloads, &Session::setMaxActiveDownloads);
    list.limit(session, u"activeUploads"_s, tr("Uploads at a time"), 0, none, &Session::maxActiveUploads, &Session::setMaxActiveUploads);
    list.limit(session, u"activeTorrents"_s, tr("Torrents at a time"), 0, none, &Session::maxActiveTorrents, &Session::setMaxActiveTorrents);
    list.flag(session, u"ignoreSlow"_s, tr("Do not count slow torrents"), &Session::ignoreSlowTorrentsForQueueing, &Session::setIgnoreSlowTorrentsForQueueing);
    list.number(session, u"slowDownloadRate"_s, tr("Slow is a download below"), 1, most, tr("KiB/s"), &Session::downloadRateForSlowTorrents, &Session::setDownloadRateForSlowTorrents).needs = u"ignoreSlow"_s;
    list.number(session, u"slowUploadRate"_s, tr("Slow is an upload below"), 1, most, tr("KiB/s"), &Session::uploadRateForSlowTorrents, &Session::setUploadRateForSlowTorrents).needs = u"ignoreSlow"_s;
    list.number(session, u"slowTime"_s, tr("Slow for at least"), 1, most, tr("seconds"), &Session::slowTorrentsInactivityTimer, &Session::setSlowTorrentsInactivityTimer).needs = u"ignoreSlow"_s;
    list.group(tr("Seeding"));
    const auto share = [&](const Kind kind, const QString &key, const QString &name, const QString &hint, const double greatest, const auto field)
    {
        const auto [get, set] = shares(field);
        Setting &setting = list.add(kind, key, name, get, set);
        setting.most = greatest;
        setting.hint = hint;
        setting.optional = kind != Kind::Choice;
        return &setting;
    };
    share(Kind::Real, u"ratio"_s, tr("Seed up to a ratio of"), tr("empty means without an end"), 9998, &BitTorrent::ShareLimits::ratioLimit);
    share(Kind::Number, u"seedTime"_s, tr("Seed for"), tr("minutes; empty means without an end"), most, &BitTorrent::ShareLimits::seedingTimeLimit);
    share(Kind::Number, u"idleTime"_s, tr("Seed without anybody"), tr("minutes; empty means without an end"), most, &BitTorrent::ShareLimits::inactiveSeedingTimeLimit);
    share(Kind::Choice, u"seedMode"_s, tr("It is enough when"), {}, 0, &BitTorrent::ShareLimits::mode)->choices = choicesOf({{u"any"_s, tr("one of these is reached")}, {u"all"_s, tr("all of these are reached")}});
    share(Kind::Choice, u"seedAction"_s, tr("Then"), {}, 0, &BitTorrent::ShareLimits::action)->choices
        = choicesOf({{u"stop"_s, tr("stop")}, {u"remove"_s, tr("remove from the list")}, {u"removeWithFiles"_s, tr("remove with the files")}, {u"superSeeding"_s, tr("begin super seeding")}});

    list.page(tr("Network"));
    list.group(tr("Connections"));
    list.choice(session, u"protocol"_s, tr("Protocol"), {{0, tr("TCP and µTP")}, {1, tr("TCP")}, {2, tr("µTP")}}, &Session::btProtocol, &Session::setBTProtocol);
    list.number(session, u"port"_s, tr("Port"), 0, 65535, tr("0 means any"), &Session::port, &Session::setPort);
    list.flag(forwarder, u"forwarding"_s, tr("Ask the router to open the port (UPnP, NAT-PMP)"), &Net::PortForwarder::isEnabled, &Net::PortForwarder::setEnabled);
    list.limit(session, u"connections"_s, tr("Connections, at most"), 2, none, &Session::maxConnections, &Session::setMaxConnections);
    list.limit(session, u"connectionsEach"_s, tr("Connections of a torrent"), 2, none, &Session::maxConnectionsPerTorrent, &Session::setMaxConnectionsPerTorrent);
    list.limit(session, u"slots"_s, tr("Uploads to peers, at most"), 1, none, &Session::maxUploads, &Session::setMaxUploads);
    list.limit(session, u"slotsEach"_s, tr("Uploads of a torrent"), 1, none, &Session::maxUploadsPerTorrent, &Session::setMaxUploadsPerTorrent);
    list.group(tr("Finding peers"));
    list.flag(session, u"dht"_s, tr("Find peers without a tracker (DHT)"), &Session::isDHTEnabled, &Session::setDHTEnabled);
    list.flag(session, u"pex"_s, tr("Exchange peers with other peers (PeX)"), &Session::isPeXEnabled, &Session::setPeXEnabled);
    list.flag(session, u"lsd"_s, tr("Find peers in the local network"), &Session::isLSDEnabled, &Session::setLSDEnabled);
    list.group(tr("Privacy"));
    list.choice(session, u"encryption"_s, tr("Encryption"), {{0, tr("when the peer can")}, {1, tr("always")}, {2, tr("never")}}, &Session::encryption, &Session::setEncryption);
    list.flag(session, u"anonymous"_s, tr("Anonymous mode: say as little of this program as possible"), &Session::isAnonymousModeEnabled, &Session::setAnonymousModeEnabled);
    list.group(tr("Trackers for new torrents"));
    list.flag(session, u"addTrackers"_s, tr("Add these to every new torrent"), &Session::isAddTrackersEnabled, &Session::setAddTrackersEnabled);
    list.text(session, u"trackers"_s, tr("Trackers"), tr("One on a line; an empty line begins the next tier"), &Session::additionalTrackers, &Session::setAdditionalTrackers, Kind::Lines).needs = u"addTrackers"_s;
    list.flag(session, u"trackersFromUrl"_s, tr("Add those listed at an address"), &Session::isAddTrackersFromURLEnabled, &Session::setAddTrackersFromURLEnabled);
    list.text(session, u"trackersUrl"_s, tr("Address of the list"), {}, &Session::additionalTrackersURL, &Session::setAdditionalTrackersURL).needs = u"trackersFromUrl"_s;
    list.group(tr("Proxy"));
    using ProxyType = Net::ProxyType;
    {
        const auto set = [&](const Kind kind, const QString &key, const QString &name, const auto field) -> Setting &
        {
            const auto [get, put] = proxy(field);
            return list.add(kind, key, name, get, put);
        };
        set(Kind::Choice, u"proxy"_s, tr("Proxy"), &Net::ProxyConfiguration::type).choices
            = choicesOf({{int(ProxyType::None), tr("none")}, {int(ProxyType::SOCKS4), u"SOCKS4"_s}, {int(ProxyType::SOCKS5), u"SOCKS5"_s}, {int(ProxyType::HTTP), u"HTTP"_s}});
        list.group(tr("Proxy"), u"proxy"_s);
        set(Kind::Text, u"proxyHost"_s, tr("Host"), &Net::ProxyConfiguration::ip);
        Setting &port = set(Kind::Number, u"proxyPort"_s, tr("Port of the proxy"), &Net::ProxyConfiguration::port);
        port.least = 1;
        port.most = 65535;
        set(Kind::Switch, u"proxyNames"_s, tr("Let the proxy look up names of hosts"), &Net::ProxyConfiguration::hostnameLookupEnabled);
        set(Kind::Switch, u"proxyLogin"_s, tr("It asks for a name and a password"), &Net::ProxyConfiguration::authEnabled);
        set(Kind::Text, u"proxyUser"_s, tr("Name for the proxy"), &Net::ProxyConfiguration::username).needs = u"proxyLogin"_s;
        Setting &password = set(Kind::Secret, u"proxyPassword"_s, tr("Password for the proxy"), &Net::ProxyConfiguration::password);
        password.needs = u"proxyLogin"_s;
        password.hint = tr("It is kept unencrypted; empty leaves it as it is");
    }
    list.flag(preferences, u"proxyBt"_s, tr("Use it for torrents"), &Preferences::useProxyForBT, &Preferences::setUseProxyForBT);
    list.flag(session, u"proxyPeers"_s, tr("Use it for connections to peers too"), &Session::isProxyPeerConnectionsEnabled, &Session::setProxyPeerConnectionsEnabled);
    list.flag(preferences, u"proxyRss"_s, tr("Use it for RSS"), &Preferences::useProxyForRSS, &Preferences::setUseProxyForRSS);
    list.flag(preferences, u"proxyOther"_s, tr("Use it for all else: lists, plugins, files"), &Preferences::useProxyForGeneralPurposes, &Preferences::setUseProxyForGeneralPurposes);
    list.group(tr("Addresses to keep away from"));
    list.flag(session, u"filter"_s, tr("Use a list of addresses (.dat, .p2p, .p2b)"), &Session::isIPFilteringEnabled, &Session::setIPFilteringEnabled);
    list.path(session, u"filterFile"_s, tr("File with the list"), Kind::File, &Session::IPFilterFile, &Session::setIPFilterFile).needs = u"filter"_s;
    list.add(Kind::Action, u"filterAgain"_s, tr("Read the list again"), [] { return QVariant(); }, [=](const QVariant &)
    {
        session->setIPFilteringEnabled(false);
        session->setIPFilteringEnabled(true);
    }).needs = u"filter"_s;
    list.flag(session, u"filterTrackers"_s, tr("The list holds for trackers too"), &Session::isTrackerFilteringEnabled, &Session::setTrackerFilteringEnabled).needs = u"filter"_s;
    list.add(Kind::Lines, u"banned"_s, tr("Banned addresses"), [=] { return session->bannedIPs().join(u'\n'); }, [=](const QVariant &value) { session->setBannedIPs(linesOf(value.toString())); }).hint = tr("One on a line");
    auto &cookies = list.add(Kind::Lines, u"cookies"_s, tr("Cookies"), [=] { return cookieLines(Net::DownloadManager::instance()->allCookies()); }, [=](const QVariant &value) { Net::DownloadManager::instance()->setAllCookies(cookiesOf(value.toString())); });
    cookies.hint = tr("For sites that ask for them, as in a cookies.txt: domain, below, path, secure, until, name and value, with tabs between");
#if TORRENT_USE_I2P
    list.group(tr("I2P"));
    list.flag(session, u"i2p"_s, tr("Use I2P"), &Session::isI2PEnabled, &Session::setI2PEnabled);
    list.group(tr("I2P"), u"i2p"_s);
    list.text(session, u"i2pHost"_s, tr("Host of I2P"), {}, &Session::I2PAddress, &Session::setI2PAddress);
    list.number(session, u"i2pPort"_s, tr("Port of I2P"), 1, 65535, {}, &Session::I2PPort, &Session::setI2PPort);
    list.flag(session, u"i2pMixed"_s, tr("Mixed mode: I2P torrents may use ordinary peers"), &Session::I2PMixedMode, &Session::setI2PMixedMode);
#if LIBTORRENT_VERSION_NUM >= 20100
    list.flag(session, u"i2pPex"_s, tr("Exchange peers inside I2P"), &Session::isI2PPeXEnabled, &Session::setI2PPeXEnabled);
#endif
#endif

    list.page(tr("When finished"));
    list.group(tr("Programs"));
    const QString signs = tr("%N name, %L category, %G tags, %F file or folder, %R folder of the torrent, %D folder it lies in, %C number of files, %Z size, %T tracker, %I and %J hashes v1 and v2, %K id, %M comment");
    list.flag(preferences, u"runAdded"_s, tr("Start a program for every new torrent"), &Preferences::isAutoRunOnTorrentAddedEnabled, &Preferences::setAutoRunOnTorrentAddedEnabled);
    list.text(preferences, u"runAddedCommand"_s, tr("Command for new ones"), signs, &Preferences::getAutoRunOnTorrentAddedProgram, &Preferences::setAutoRunOnTorrentAddedProgram).needs = u"runAdded"_s;
    list.flag(preferences, u"runFinished"_s, tr("Start a program for every finished torrent"), &Preferences::isAutoRunOnTorrentFinishedEnabled, &Preferences::setAutoRunOnTorrentFinishedEnabled);
    list.text(preferences, u"runFinishedCommand"_s, tr("Command for finished ones"), signs, &Preferences::getAutoRunOnTorrentFinishedProgram, &Preferences::setAutoRunOnTorrentFinishedProgram).needs = u"runFinished"_s;
#ifdef Q_OS_WIN
    list.flag(preferences, u"runConsole"_s, tr("Show the console of these programs"), &Preferences::isAutoRunConsoleEnabled, &Preferences::setAutoRunConsoleEnabled);
#endif
    list.group(tr("Letters"));
    list.flag(preferences, u"mail"_s, tr("Send a letter about finished torrents"), &Preferences::isMailNotificationEnabled, &Preferences::setMailNotificationEnabled);
    list.group(tr("Letters"), u"mail"_s);
    list.text(preferences, u"mailFrom"_s, tr("From whom"), {}, &Preferences::getMailNotificationSender, &Preferences::setMailNotificationSender);
    list.text(preferences, u"mailTo"_s, tr("To whom"), {}, &Preferences::getMailNotificationEmail, &Preferences::setMailNotificationEmail);
    list.text(preferences, u"mailServer"_s, tr("Mail server (SMTP)"), tr("host or host:port"), &Preferences::getMailNotificationSMTP, &Preferences::setMailNotificationSMTP);
    list.choice(preferences, u"mailSafe"_s, tr("Encryption of letters"), {{int(Net::SMTPEncryptionType::None), tr("none")}, {int(Net::SMTPEncryptionType::STARTTLS), u"STARTTLS"_s}, {int(Net::SMTPEncryptionType::SMTPS), u"SMTPS"_s}}
        , &Preferences::getMailNotificationSMTPEncryptionType, &Preferences::setMailNotificationSMTPEncryptionType);
    list.flag(preferences, u"mailLogin"_s, tr("The server asks for a name and a password"), &Preferences::getMailNotificationSMTPAuth, &Preferences::setMailNotificationSMTPAuth);
    list.text(preferences, u"mailUser"_s, tr("Name at the mail server"), {}, &Preferences::getMailNotificationSMTPUsername, &Preferences::setMailNotificationSMTPUsername).needs = u"mailLogin"_s;
    list.text(preferences, u"mailPassword"_s, tr("Password at the mail server"), tr("It is kept unencrypted; empty leaves it as it is"), &Preferences::getMailNotificationSMTPPassword, &Preferences::setMailNotificationSMTPPassword, Kind::Secret).needs = u"mailLogin"_s;
    list.add(Kind::Action, u"mailTest"_s, tr("Send a trial"), [] { return QVariant(); }, [=](const QVariant &) { host->sendTestEmail(); });
    list.group(tr("Sleep"));
    {
        // Several switches in the engine, of which only one makes sense at a time.
        Setting &done = list.add(Kind::Choice, u"whenDone"_s, tr("When everything is finished"), [=]
        {
            return QVariant(preferences->shutdownqBTWhenDownloadsComplete() ? 1 : preferences->suspendWhenDownloadsComplete() ? 2 : preferences->hibernateWhenDownloadsComplete() ? 3
                : preferences->shutdownWhenDownloadsComplete() ? 4 : preferences->rebootWhenDownloadsComplete() ? 5 : 0);
        }, [=](const QVariant &value)
        {
            const int wanted = value.toInt();
            preferences->setShutdownqBTWhenDownloadsComplete(wanted == 1);
            preferences->setSuspendWhenDownloadsComplete(wanted == 2);
            preferences->setHibernateWhenDownloadsComplete(wanted == 3);
            preferences->setShutdownWhenDownloadsComplete(wanted == 4);
            preferences->setRebootWhenDownloadsComplete(wanted == 5);
        });
        const QStringList texts {tr("nothing more"), tr("end the program"), tr("sleep"), tr("hibernate"), tr("switch the computer off"), tr("start the computer again")};
        for (int at = 0; at < texts.size(); ++at)
            done.choices.append(QVariantMap {{u"value"_s, at}, {u"text"_s, texts.at(at)}});
        done.hint = tr("The program asks before and waits a little");
    }
    list.flag(preferences, u"awakeDownloading"_s, tr("Keep the computer awake while torrents are downloaded"), &Preferences::preventFromSuspendWhenDownloading, &Preferences::setPreventFromSuspendWhenDownloading);
    list.flag(preferences, u"awakeSeeding"_s, tr("Keep the computer awake while torrents are seeded"), &Preferences::preventFromSuspendWhenSeeding, &Preferences::setPreventFromSuspendWhenSeeding);

    list.page(tr("RSS and search"));
    list.group(tr("RSS"));
    {
        auto *rss = RSS::Session::instance();
        auto *rules = RSS::AutoDownloader::instance();
        list.flag(rss, u"rss"_s, tr("Fetch the feeds by themselves"), &RSS::Session::isProcessingEnabled, &RSS::Session::setProcessingEnabled);
        list.number(rss, u"rssInterval"_s, tr("Every"), 1, 999'999, tr("minutes"), &RSS::Session::refreshInterval, &RSS::Session::setRefreshInterval);
        Setting &delay = list.add(Kind::Number, u"rssDelay"_s, tr("Wait between two from one host"), [=] { return QVariant(qlonglong(rss->fetchDelay().count())); }, [=](const QVariant &value) { rss->setFetchDelay(std::chrono::seconds(value.toLongLong())); });
        delay.most = most;
        delay.hint = tr("seconds");
        list.number(rss, u"rssArticles"_s, tr("Articles to keep of a feed"), 0, most, tr("0 means all of them"), &RSS::Session::maxArticlesPerFeed, &RSS::Session::setMaxArticlesPerFeed);
        list.flag(rules, u"rssRules"_s, tr("Download by the rules"), &RSS::AutoDownloader::isProcessingEnabled, &RSS::AutoDownloader::setProcessingEnabled);
        list.flag(rules, u"rssRepacks"_s, tr("Rules may take a better version of an episode (REPACK, PROPER)"), &RSS::AutoDownloader::downloadRepacks, &RSS::AutoDownloader::setDownloadRepacks);
        list.add(Kind::Lines, u"rssEpisodes"_s, tr("How the number of an episode is written"), [=] { return rules->smartEpisodeFilters().join(u'\n'); }, [=](const QVariant &value) { rules->setSmartEpisodeFilters(linesOf(value.toString())); }).hint = tr("Regular expressions, one on a line");
    }
    list.group(tr("Search"));
    list.flag(preferences, u"searchJobs"_s, tr("Keep searches for the next start"), &Preferences::storeSearchJobs, &Preferences::setStoreSearchJobs);
    list.flag(preferences, u"searchResults"_s, tr("Keep what they have found too"), &Preferences::storeSearchJobResults, &Preferences::setStoreSearchJobResults).needs = u"searchJobs"_s;
    list.number(preferences, u"searchHistory"_s, tr("Earlier searches to remember"), 0, 99, {}, &Preferences::searchHistoryLength, &Preferences::setSearchHistoryLength);
    list.path(preferences, u"python"_s, tr("Python"), Kind::File, &Preferences::getPythonExecutablePath, &Preferences::setPythonExecutablePath).hint = tr("The plugins need it; empty means to look for it");

    list.page(tr("Web interface"));
    list.group(tr("Web interface"));
    list.flag(preferences, u"web"_s, tr("Let a browser control the torrents"), &Preferences::isWebUIEnabled, &Preferences::setWebUIEnabled);
    list.group(tr("Web interface"), u"web"_s);
    list.text(preferences, u"webAddress"_s, tr("Address"), tr("* means all of this computer, 127.0.0.1 only this computer itself"), &Preferences::getWebUIAddress, &Preferences::setWebUIAddress);
    list.number(preferences, u"webPort"_s, tr("Port of the web interface"), 1, 65535, {}, &Preferences::getWebUIPort, &Preferences::setWebUIPort);
    list.flag(preferences, u"webForwarding"_s, tr("Ask the router to open this port too"), &Preferences::useUPnPForWebUIPort, &Preferences::setUPnPForWebUIPort);
    {
        Setting &language = list.add(Kind::Choice, u"webLanguage"_s, tr("Language of its pages"), [=] { return QVariant(preferences->getLocale()); }, [=](const QVariant &value) { preferences->setLocale(value.toString()); });
        QStringList codes {u"en"_s};
        for (const QString &file : QDir(u":/www/translations"_s).entryList({u"webui_*.qm"_s}, QDir::Files, QDir::Name))
            codes.append(file.sliced(6).chopped(3));
        codes.removeDuplicates();
        const QString now = preferences->getLocale();
        if (!codes.contains(now))
            codes.prepend(now);
        for (const QString &code : std::as_const(codes))
        {
            const QString name = QLocale(code.section(u'@', 0, 0)).nativeLanguageName();
            language.choices.append(QVariantMap {{u"value"_s, code}, {u"text"_s, name.isEmpty() ? code : u"%1 (%2)"_s.arg(name, code)}});
        }
    }
    list.add(Kind::Action, u"webOpen"_s, tr("Open it here"), [] { return QVariant(); }, [=](const QVariant &) { if (const QString address = host->webAddress(); !address.isEmpty()) QDesktopServices::openUrl(QUrl(address)); });
    list.group(tr("Who may come in"), u"web"_s);
    list.text(preferences, u"webUser"_s, tr("Name"), {}, &Preferences::getWebUIUsername, &Preferences::setWebUIUsername);
    list.add(Kind::Secret, u"webPassword"_s, tr("Password"), [] { return QString(); }, [=](const QVariant &value) { preferences->setWebUIPassword(Utils::Password::PBKDF2::generate(value.toString())); }).hint = tr("At least 6 characters; empty leaves it as it is");
    list.add(Kind::Switch, u"webLocal"_s, tr("Let programs of this computer in without a password"), [=] { return !preferences->isWebUILocalAuthEnabled(); }, [=](const QVariant &value) { preferences->setWebUILocalAuthEnabled(!value.toBool()); });
    list.flag(preferences, u"webSubnets"_s, tr("Let some networks in without a password"), &Preferences::isWebUIAuthSubnetWhitelistEnabled, &Preferences::setWebUIAuthSubnetWhitelistEnabled);
    auto &nets = list.add(Kind::Lines, u"webSubnetList"_s, tr("These networks"), [] { return subnets(); }, [=](const QVariant &value) { preferences->setWebUIAuthSubnetWhitelist(linesOf(value.toString())); });
    nets.hint = tr("One on a line, such as 192.168.1.0/24");
    nets.needs = u"webSubnets"_s;
    list.number(preferences, u"webTries"_s, tr("Wrong passwords before a ban"), 0, most, tr("0 means no ban"), &Preferences::getWebUIMaxAuthFailCount, &Preferences::setWebUIMaxAuthFailCount);
    Setting &ban = list.add(Kind::Number, u"webBan"_s, tr("A ban lasts"), [=] { return QVariant(qlonglong(preferences->getWebUIBanDuration().count())); }, [=](const QVariant &value) { preferences->setWebUIBanDuration(std::chrono::seconds(value.toLongLong())); });
    ban.least = 1;
    ban.most = most;
    ban.hint = tr("seconds");
    list.number(preferences, u"webSession"_s, tr("Log out after"), 0, most, tr("seconds without doing anything; 0 means never"), &Preferences::getWebUISessionTimeout, &Preferences::setWebUISessionTimeout);
    list.number(preferences, u"webSessions"_s, tr("Logged in at a time"), 0, most, tr("0 means any number"), &Preferences::getWebUISessionsCountLimit, &Preferences::setWebUISessionsCountLimit);
    auto &key = list.add(Kind::Text, u"webKey"_s, tr("Key for programs"), [=] { return preferences->getWebUIApiKey(); }, [=](const QVariant &value) { preferences->setWebUIApiKey(value.toString().trimmed()); });
    key.hint = tr("Empty means that there is none");
    list.add(Kind::Action, u"webNewKey"_s, tr("Make a new key"), [] { return QVariant(); }, [=](const QVariant &) { preferences->setWebUIApiKey(Utils::APIKey::generate()); });
    list.group(tr("Safety"), u"web"_s);
    list.flag(preferences, u"webHttps"_s, tr("Use HTTPS"), &Preferences::isWebUIHttpsEnabled, &Preferences::setWebUIHttpsEnabled);
    list.path(preferences, u"webCertificate"_s, tr("Certificate"), Kind::File, &Preferences::getWebUIHttpsCertificatePath, &Preferences::setWebUIHttpsCertificatePath).needs = u"webHttps"_s;
    list.path(preferences, u"webKeyFile"_s, tr("Key of the certificate"), Kind::File, &Preferences::getWebUIHttpsKeyPath, &Preferences::setWebUIHttpsKeyPath).needs = u"webHttps"_s;
    list.flag(preferences, u"webFrames"_s, tr("Do not let other pages show it inside them (clickjacking)"), &Preferences::isWebUIClickjackingProtectionEnabled, &Preferences::setWebUIClickjackingProtectionEnabled);
    list.flag(preferences, u"webCsrf"_s, tr("Do not take orders from other pages (CSRF)"), &Preferences::isWebUICSRFProtectionEnabled, &Preferences::setWebUICSRFProtectionEnabled);
    list.flag(preferences, u"webCookie"_s, tr("Send the cookie by HTTPS only"), &Preferences::isWebUISecureCookieEnabled, &Preferences::setWebUISecureCookieEnabled);
    list.flag(preferences, u"webHosts"_s, tr("Answer only to certain names of this computer"), &Preferences::isWebUIHostHeaderValidationEnabled, &Preferences::setWebUIHostHeaderValidationEnabled);
    list.text(preferences, u"webHostList"_s, tr("These names"), tr("with ; between; * and ? stand for any characters"), &Preferences::getServerDomains, &Preferences::setServerDomains).needs = u"webHosts"_s;
    list.flag(preferences, u"webHeaders"_s, tr("Send further headers"), &Preferences::isWebUICustomHTTPHeadersEnabled, &Preferences::setWebUICustomHTTPHeadersEnabled);
    list.text(preferences, u"webHeaderList"_s, tr("Headers"), tr("Name: value, one on a line"), &Preferences::getWebUICustomHTTPHeaders, &Preferences::setWebUICustomHTTPHeaders, Kind::Lines).needs = u"webHeaders"_s;
    list.flag(preferences, u"webProxy"_s, tr("It stands behind a reverse proxy"), &Preferences::isWebUIReverseProxySupportEnabled, &Preferences::setWebUIReverseProxySupportEnabled);
    list.text(preferences, u"webProxies"_s, tr("Proxies to trust"), tr("with ; between"), &Preferences::getWebUITrustedReverseProxiesList, &Preferences::setWebUITrustedReverseProxiesList).needs = u"webProxy"_s;
    list.group(tr("Another look and another address"), u"web"_s);
    list.flag(preferences, u"webOther"_s, tr("Use other pages than the ones built in"), &Preferences::isAltWebUIEnabled, &Preferences::setAltWebUIEnabled);
    list.path(preferences, u"webFolder"_s, tr("Folder with the pages"), Kind::Folder, &Preferences::getWebUIRootFolder, &Preferences::setWebUIRootFolder).needs = u"webOther"_s;
    list.flag(preferences, u"dyn"_s, tr("Tell a service of names the address of this computer"), &Preferences::isDynDNSEnabled, &Preferences::setDynDNSEnabled);
    list.choice(preferences, u"dynService"_s, tr("Service"), {{int(DNS::Service::DynDNS), u"DynDNS"_s}, {int(DNS::Service::NoIP), u"No-IP"_s}}, &Preferences::getDynDNSService, &Preferences::setDynDNSService).needs = u"dyn"_s;
    list.text(preferences, u"dynName"_s, tr("Name of this computer"), {}, &Preferences::getDynDomainName, &Preferences::setDynDomainName).needs = u"dyn"_s;
    list.text(preferences, u"dynUser"_s, tr("Name at the service"), {}, &Preferences::getDynDNSUsername, &Preferences::setDynDNSUsername).needs = u"dyn"_s;
    list.text(preferences, u"dynPassword"_s, tr("Password at the service"), tr("It is kept unencrypted; empty leaves it as it is"), &Preferences::getDynDNSPassword, &Preferences::setDynDNSPassword, Kind::Secret).needs = u"dyn"_s;

    list.page(tr("Advanced"));
    list.group(tr("Program"));
    list.choice(session, u"storage"_s, tr("Keep the state of torrents in"), {{0, tr("files")}, {1, tr("a database (SQLite, for trial)")}}, &Session::resumeDataStorageType, &Session::setResumeDataStorageType).hint = restart;
    list.number(session, u"saveState"_s, tr("Save the state every"), 0, most, tr("minutes; 0 means only at the end"), &Session::saveResumeDataInterval, &Session::setSaveResumeDataInterval);
    Setting &statistics = list.add(Kind::Number, u"saveStatistics"_s, tr("Save the statistics every"), [=] { return QVariant(qlonglong(session->saveStatisticsInterval().count())); }, [=](const QVariant &value) { session->setSaveStatisticsInterval(std::chrono::minutes(value.toLongLong())); });
    statistics.most = most;
    statistics.hint = tr("minutes; 0 means only at the end");
    list.number(session, u"refresh"_s, tr("Look for changes every"), 30, 99'999, tr("milliseconds"), &Session::refreshInterval, &Session::setRefreshInterval);
    list.flag(session, u"startPaused"_s, tr("Begin with the network paused"), &Session::isStartPaused, &Session::setStartPaused);
    Setting &shutdown = list.number(session, u"shutdownTime"_s, tr("At the end, wait for trackers"), 0, most, tr("seconds; empty means as long as it takes"), &Session::shutdownTimeout, &Session::setShutdownTimeout);
    shutdown.optional = true;
    list.flag(preferences, u"recheck"_s, tr("Check the files once more when finished"), static_cast<bool (Preferences::*)() const>(&Preferences::recheckTorrentsOnCompletion), static_cast<void (Preferences::*)(bool)>(&Preferences::recheckTorrentsOnCompletion));
    list.number(session, u"checking"_s, tr("Torrents to check at a time"), -1, most, tr("-1 means any number"), &Session::maxActiveCheckingTorrents, &Session::setMaxActiveCheckingTorrents);
    list.flag(preferences, u"countries"_s, tr("Show countries of peers"), static_cast<bool (Preferences::*)() const>(&Preferences::resolvePeerCountries), static_cast<void (Preferences::*)(bool)>(&Preferences::resolvePeerCountries));
    list.flag(preferences, u"hostNames"_s, tr("Show names of the hosts of peers"), static_cast<bool (Preferences::*)() const>(&Preferences::resolvePeerHostNames), static_cast<void (Preferences::*)(bool)>(&Preferences::resolvePeerHostNames));
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    list.flag(preferences, u"mark"_s, tr("Mark downloaded files as coming from the network"), &Preferences::isMarkOfTheWebEnabled, &Preferences::setMarkOfTheWebEnabled);
#endif
    list.flag(preferences, u"ignoreSsl"_s, tr("Ignore wrong certificates of sites (unsafe)"), &Preferences::isIgnoreSSLErrors, &Preferences::setIgnoreSSLErrors);
    list.number(preferences, u"torrentSize"_s, tr("Largest torrent file"), 1, most / 1024 / 1024, tr("MiB"), &Preferences::getTorrentFileSizeLimit, &Preferences::setTorrentFileSizeLimit, 1024 * 1024);
    list.number(preferences, u"bdecodeDepth"_s, tr("Bdecode depth limit"), 0, most, {}, &Preferences::getBdecodeDepthLimit, &Preferences::setBdecodeDepthLimit);
    list.number(preferences, u"bdecodeTokens"_s, tr("Bdecode token limit"), 0, most, {}, &Preferences::getBdecodeTokenLimit, &Preferences::setBdecodeTokenLimit);
    list.text(host, u"instance"_s, tr("Name of this instance"), tr("The web interface shows it"), &Host::instanceName, &Host::setInstanceName);
    list.flag(session, u"warnSlow"_s, tr("Note in the log what makes torrents slow"), &Session::isPerformanceWarningEnabled, &Session::setPerformanceWarningEnabled);
    list.group(tr("Log in a file"));
    list.flag(host, u"log"_s, tr("Write the log to a file"), &Host::isFileLoggerEnabled, &Host::setFileLoggerEnabled);
    list.group(tr("Log in a file"), u"log"_s);
    list.path(host, u"logFolder"_s, tr("Folder of the log"), Kind::Folder, &Host::fileLoggerPath, &Host::setFileLoggerPath);
    list.flag(host, u"logBackup"_s, tr("Begin a new file when it is too large"), &Host::isFileLoggerBackup, &Host::setFileLoggerBackup);
    list.number(host, u"logSize"_s, tr("Too large is"), 1, 1'024'000, tr("KiB"), &Host::fileLoggerMaxSize, &Host::setFileLoggerMaxSize, 1024);
    list.flag(host, u"logDeleteOld"_s, tr("Delete old files"), &Host::isFileLoggerDeleteOld, &Host::setFileLoggerDeleteOld);
    list.number(host, u"logAge"_s, tr("Old is"), 1, 365, {}, &Host::fileLoggerAge, &Host::setFileLoggerAge).needs = u"logDeleteOld"_s;
    list.choice(host, u"logAgeType"_s, tr("Counted in"), {{0, tr("days")}, {1, tr("months")}, {2, tr("years")}}, &Host::fileLoggerAgeType, &Host::setFileLoggerAgeType).needs = u"logDeleteOld"_s;
    list.group(tr("Network interface"));
    {
        QList<std::pair<QVariant, QString>> cards {{QString(), tr("any")}};
        QList<std::pair<QVariant, QString>> addresses {{QString(), tr("all of them")}, {u"0.0.0.0"_s, tr("all of IPv4")}, {u"::"_s, tr("all of IPv6")}};
        for (const QNetworkInterface &card : QNetworkInterface::allInterfaces())
        {
            cards.append({card.name(), card.humanReadableName()});
            for (const QNetworkAddressEntry &entry : card.addressEntries())
            {
                if (const QHostAddress address = entry.ip(); !address.isLoopback() && !address.isLinkLocal())
                    addresses.append({address.toString(), u"%1 (%2)"_s.arg(address.toString(), card.humanReadableName())});
            }
        }
        // One that is gone just now, such as a VPN, stays chosen.
        if (const QString now = session->networkInterface(); std::ranges::none_of(cards, [&](const auto &card) { return card.first == now; }))
            cards.append({now, session->networkInterfaceName().isEmpty() ? now : session->networkInterfaceName()});
        if (const QString now = session->networkInterfaceAddress(); std::ranges::none_of(addresses, [&](const auto &address) { return address.first == now; }))
            addresses.append({now, now});
        list.add(Kind::Choice, u"card"_s, tr("Network interface"), [=] { return session->networkInterface(); }, [=](const QVariant &value)
        {
            session->setNetworkInterface(value.toString());
            const auto card = std::ranges::find_if(cards, [&](const auto &one) { return one.first == value; });
            session->setNetworkInterfaceName(value.toString().isEmpty() || card == cards.end() ? QString() : card->second);
        }).choices = choicesOf(cards);
        list.add(Kind::Choice, u"address"_s, tr("Address to use"), [=] { return session->networkInterfaceAddress(); }, [=](const QVariant &value) { session->setNetworkInterfaceAddress(value.toString()); }).choices = choicesOf(addresses);
    }
    list.number(session, u"portsFrom"_s, tr("Outgoing ports from"), 0, 65535, tr("0 means any"), &Session::outgoingPortsMin, &Session::setOutgoingPortsMin);
    list.number(session, u"portsTo"_s, tr("Outgoing ports up to"), 0, 65535, tr("0 means any"), &Session::outgoingPortsMax, &Session::setOutgoingPortsMax);
    list.number(session, u"lease"_s, tr("UPnP lease duration"), 0, most, tr("seconds; 0 means for ever"), &Session::UPnPLeaseDuration, &Session::setUPnPLeaseDuration);
    list.number(session, u"dscp"_s, tr("DSCP for connections to peers"), 0, 255, {}, &Session::peerDSCP, &Session::setPeerDSCP);
    list.choice(session, u"mixedMode"_s, tr("µTP beside TCP"), {{0, tr("prefer TCP")}, {1, tr("by the number of peers (slows TCP)")}}, &Session::utpMixedMode, &Session::setUtpMixedMode);
    list.flag(session, u"manyPerIp"_s, tr("Allow several connections from one address"), &Session::multiConnectionsPerIpEnabled, &Session::setMultiConnectionsPerIpEnabled);
#if LIBTORRENT_VERSION_NUM >= 20013
    list.flag(session, u"manyPerId"_s, tr("Allow several connections from one peer ID"), &Session::multiConnectionsPerPeerIDEnabled, &Session::setMultiConnectionsPerPeerIDEnabled);
#endif
    list.flag(session, u"noLowPorts"_s, tr("Do not connect to peers on ports below 1024"), &Session::blockPeersOnPrivilegedPorts, &Session::setBlockPeersOnPrivilegedPorts);
    list.number(session, u"dnsCache"_s, tr("Remember addresses of hosts for"), 0, most, tr("seconds"), &Session::hostnameCacheTTL, &Session::setHostnameCacheTTL);
    list.group(tr("Trackers"));
    list.flag(session, u"allTrackers"_s, tr("Always ask all trackers of a tier"), &Session::announceToAllTrackers, &Session::setAnnounceToAllTrackers);
    list.flag(session, u"allTiers"_s, tr("Always ask all tiers"), &Session::announceToAllTiers, &Session::setAnnounceToAllTiers);
    list.text(session, u"announceIp"_s, tr("Address to tell the trackers"), tr("After the next start; empty means the real one"), &Session::announceIP, &Session::setAnnounceIP);
    list.number(session, u"announcePort"_s, tr("Port to tell the trackers"), 0, 65535, tr("After the next start; 0 means the real one"), &Session::announcePort, &Session::setAnnouncePort);
    list.flag(session, u"announceAgain"_s, tr("Ask again when the own address or port has changed"), &Session::isReannounceWhenAddressChangedEnabled, &Session::setReannounceWhenAddressChangedEnabled);
    list.number(session, u"announces"_s, tr("Trackers to ask at a time"), 0, most, {}, &Session::maxConcurrentHTTPAnnounces, &Session::setMaxConcurrentHTTPAnnounces);
    list.number(session, u"stopTimeout"_s, tr("Wait for a tracker when stopping"), 0, most, tr("seconds; 0 means not at all"), &Session::stopTrackerTimeout, &Session::setStopTrackerTimeout);
    list.flag(session, u"checkHttps"_s, tr("Look at the certificates of trackers"), &Session::validateHTTPSTrackerCertificate, &Session::setValidateHTTPSTrackerCertificate);
    list.flag(session, u"ssrf"_s, tr("Do not let trackers lead to addresses of this network (SSRF)"), &Session::isSSRFMitigationEnabled, &Session::setSSRFMitigationEnabled);
    list.flag(session, u"idn"_s, tr("Allow names of hosts with letters of other languages (IDN)"), &Session::isIDNSupportEnabled, &Session::setIDNSupportEnabled);
    list.text(session, u"dhtNodes"_s, tr("DHT bootstrap nodes"), tr("Empty means the usual ones"), &Session::getDHTBootstrapNodes, &Session::setDHTBootstrapNodes);
#if LIBTORRENT_VERSION_NUM >= 20100
    list.text(session, u"stun"_s, tr("STUN server for WebTorrent"), {}, &Session::getWebTorrentSTUNServer, &Session::setWebTorrentSTUNServer);
#endif
    list.flag(session, u"tracker"_s, tr("Be a tracker for others"), &Session::isTrackerEnabled, &Session::setTrackerEnabled);
    list.number(preferences, u"trackerPort"_s, tr("Port of the own tracker"), 1, 65535, {}, &Preferences::getTrackerPort, &Preferences::setTrackerPort).needs = u"tracker"_s;
    list.flag(preferences, u"trackerForwarding"_s, tr("Ask the router to open the port of the own tracker"), &Preferences::isTrackerPortForwardingEnabled, &Preferences::setTrackerPortForwardingEnabled).needs = u"tracker"_s;
    list.group(tr("libtorrent: disk"));
    list.number(session, u"aioThreads"_s, tr("Asynchronous I/O threads"), 1, 1024, {}, &Session::asyncIOThreads, &Session::setAsyncIOThreads);
#ifdef QBT_USES_LIBTORRENT2
    list.number(session, u"hashThreads"_s, tr("Hashing threads"), 1, 1024, {}, &Session::hashingThreads, &Session::setHashingThreads);
#endif
    list.number(session, u"filePool"_s, tr("Files open at a time"), 1, most, {}, &Session::filePoolSize, &Session::setFilePoolSize);
    list.number(session, u"checkMemory"_s, tr("Memory for checking"), 1, 1024, tr("MiB"), &Session::checkingMemUsage, &Session::setCheckingMemUsage);
#ifndef QBT_USES_LIBTORRENT2
    list.number(session, u"cache"_s, tr("Disk cache"), -1, 33'554'431, tr("MiB; -1 means as fits"), &Session::diskCacheSize, &Session::setDiskCacheSize);
    list.number(session, u"cacheTime"_s, tr("Keep in the disk cache for"), 1, most, tr("seconds"), &Session::diskCacheTTL, &Session::setDiskCacheTTL);
    list.flag(session, u"coalesce"_s, tr("Coalesce reads and writes"), &Session::isCoalesceReadWriteEnabled, &Session::setCoalesceReadWriteEnabled);
#endif
    list.number(session, u"diskQueue"_s, tr("Disk queue size"), 1, most / 1024, tr("KiB"), &Session::diskQueueSize, &Session::setDiskQueueSize, 1024);
#ifdef QBT_USES_LIBTORRENT2
    list.choice(session, u"diskIo"_s, tr("Way to the disk"), {{0, tr("as usual")}, {1, tr("memory mapped files")}, {2, u"POSIX"_s}, {3, tr("simple pread/pwrite")}
#if LIBTORRENT_VERSION_NUM >= 20100
        , {4, u"pread/pwrite"_s}
#endif
        }, &Session::diskIOType, &Session::setDiskIOType).hint = restart;
#endif
    list.choice(session, u"diskRead"_s, tr("Cache of the system for reading"), {{0, tr("off")}, {1, tr("on")}}, &Session::diskIOReadMode, &Session::setDiskIOReadMode);
    list.choice(session, u"diskWrite"_s, tr("Cache of the system for writing"), {{0, tr("off")}, {1, tr("on")}
#ifdef QBT_USES_LIBTORRENT2
        , {2, tr("write through")}
#endif
        }, &Session::diskIOWriteMode, &Session::setDiskIOWriteMode);
    list.flag(session, u"affinity"_s, tr("Piece extent affinity"), &Session::usePieceExtentAffinity, &Session::setPieceExtentAffinity);
#ifdef Q_OS_WIN
    list.number(host, u"memory"_s, tr("Memory of the program, at most"), 1, most, tr("MiB"), &Host::memoryWorkingSetLimit, &Host::setMemoryWorkingSetLimit);
    list.choice(host, u"memoryPriority"_s, tr("Priority of its memory"), {{0, tr("normal")}, {1, tr("below normal")}, {2, tr("medium")}, {3, tr("low")}, {4, tr("very low")}}, &Host::processMemoryPriority, &Host::setProcessMemoryPriority);
#endif
    list.group(tr("libtorrent: peers"));
    list.flag(session, u"suggest"_s, tr("Suggest pieces to peers"), &Session::isSuggestModeEnabled, &Session::setSuggestMode);
    list.number(session, u"watermark"_s, tr("Send buffer watermark"), 1, most, tr("KiB"), &Session::sendBufferWatermark, &Session::setSendBufferWatermark);
    list.number(session, u"lowWatermark"_s, tr("Send buffer low watermark"), 1, most, tr("KiB"), &Session::sendBufferLowWatermark, &Session::setSendBufferLowWatermark);
    list.number(session, u"watermarkFactor"_s, tr("Send buffer watermark factor"), 1, most, u"%"_s, &Session::sendBufferWatermarkFactor, &Session::setSendBufferWatermarkFactor);
    list.number(session, u"connectionSpeed"_s, tr("New connections in a second"), 0, most, {}, &Session::connectionSpeed, &Session::setConnectionSpeed);
    list.flag(session, u"seedOutgoing"_s, tr("Look for peers also when seeding"), &Session::isSeedingOutgoingConnectionsEnabled, &Session::setSeedingOutgoingConnections);
    list.number(session, u"socketSend"_s, tr("Socket send buffer"), 0, most / 1024, tr("KiB; 0 means as the system has it"), &Session::socketSendBufferSize, &Session::setSocketSendBufferSize, 1024);
    list.number(session, u"socketReceive"_s, tr("Socket receive buffer"), 0, most / 1024, tr("KiB; 0 means as the system has it"), &Session::socketReceiveBufferSize, &Session::setSocketReceiveBufferSize, 1024);
    list.number(session, u"backlog"_s, tr("Socket backlog"), 1, most, {}, &Session::socketBacklogSize, &Session::setSocketBacklogSize);
    list.choice(session, u"choking"_s, tr("Number of upload slots"), {{0, tr("fixed")}, {1, tr("by the upload speed")}}, &Session::chokingAlgorithm, &Session::setChokingAlgorithm);
    list.choice(session, u"seedChoking"_s, tr("Who gets the upload"), {{0, tr("everybody in turn")}, {1, tr("the fastest")}, {2, tr("no leechers")}}, &Session::seedChokingAlgorithm, &Session::setSeedChokingAlgorithm);
    list.number(session, u"turnover"_s, tr("Peers to exchange for others"), 0, 100, u"%"_s, &Session::peerTurnover, &Session::setPeerTurnover);
    list.number(session, u"turnoverCutoff"_s, tr("Exchange them above"), 0, 100, tr("% of the connections"), &Session::peerTurnoverCutoff, &Session::setPeerTurnoverCutoff);
    list.number(session, u"turnoverInterval"_s, tr("Exchange them every"), 30, 3600, tr("seconds"), &Session::peerTurnoverInterval, &Session::setPeerTurnoverInterval);
    list.number(session, u"requests"_s, tr("Requests to one peer at a time"), 1, most, {}, &Session::requestQueueSize, &Session::setRequestQueueSize);
    list.number(session, u"requestsFrom"_s, tr("Requests from one peer at a time"), 1, most, {}, &Session::maxOutstandingBlockRequests, &Session::setMaxOutstandingBlockRequests);
#if TORRENT_USE_I2P
    list.group(tr("libtorrent: I2P"), u"i2p"_s);
    list.number(session, u"i2pInQuantity"_s, tr("Inbound tunnels"), 1, 16, {}, &Session::I2PInboundQuantity, &Session::setI2PInboundQuantity);
    list.number(session, u"i2pOutQuantity"_s, tr("Outbound tunnels"), 1, 16, {}, &Session::I2POutboundQuantity, &Session::setI2POutboundQuantity);
    list.number(session, u"i2pInLength"_s, tr("Length of inbound tunnels"), 0, 7, {}, &Session::I2PInboundLength, &Session::setI2PInboundLength);
    list.number(session, u"i2pOutLength"_s, tr("Length of outbound tunnels"), 0, 7, {}, &Session::I2POutboundLength, &Session::setI2POutboundLength);
#if LIBTORRENT_VERSION_NUM >= 20012
    list.number(session, u"i2pInVariance"_s, tr("Variance of inbound tunnels"), -7, 7, {}, &Session::I2PInboundLengthVariance, &Session::setI2PInboundLengthVariance);
    list.number(session, u"i2pOutVariance"_s, tr("Variance of outbound tunnels"), -7, 7, {}, &Session::I2POutboundLengthVariance, &Session::setI2POutboundLengthVariance);
#endif
#endif
    return list.take();
}

QString QbtEngine::apply(const QList<Setting> &changed, const QVariantMap &values)
{
    const auto will = [&](const QString &key, const QVariant &now) { return values.contains(key) ? values.value(key) : now; };
    const auto *preferences = Preferences::instance();
    if (const QString folder = values.value(u"folder"_s).toString(); values.contains(u"folder"_s) && !QTemporaryFile(folder + u"/torrent-quick-XXXXXX"_s).open())
        return tr("Nothing can be written into %1").arg(folder);
    if (will(u"web"_s, preferences->isWebUIEnabled()).toBool())
    {
        const QString password = values.value(u"webPassword"_s).toString();
        if (password.isEmpty() && preferences->getWebUIPassword().isEmpty())
            return tr("The web interface needs a password");
        if (!password.isEmpty() && password.size() < 6)
            return tr("The password must have at least 6 characters");
        const QString user = will(u"webUser"_s, preferences->getWebUIUsername()).toString();
        if (user.size() < 3 || user.contains(u':'))
            return tr("The name must have at least 3 characters and no colon");
        const QString address = will(u"webAddress"_s, preferences->getWebUIAddress()).toString().trimmed();
        if (address != u"*" && !address.isEmpty() && QHostAddress(address).isNull())
            return tr("The web interface needs * or an address");
    }
    if (const QString key = values.value(u"webKey"_s).toString().trimmed(); !key.isEmpty() && !Utils::APIKey::isValid(key))
        return tr("This key does not look like one; better make a new one");
    if (values.contains(u"cookies"_s))
    {
        bool sound = true;
        cookiesOf(values.value(u"cookies"_s).toString(), &sound);
        if (!sound)
            return tr("A line of the cookies has not seven parts with tabs between");
    }
    for (const QString &line : linesOf(values.value(u"banned"_s).toString()))
    {
        if (QHostAddress(line).isNull())
            return tr("This is not an address: %1").arg(line);
    }
    for (const QString &line : linesOf(values.value(u"webSubnetList"_s).toString()))
    {
        if (!Utils::Net::parseSubnet(line))
            return tr("This is not a network: %1").arg(line);
    }
    if (const QString address = values.value(u"announceIp"_s).toString().trimmed(); !address.isEmpty() && QHostAddress(address).isNull())
        return tr("This is not an address: %1").arg(address);

    for (const Setting &setting : changed)
        setting.set(values.value(setting.key));
    Preferences::instance()->apply();
    SettingsStorage::instance()->save();
    return {};
}
