#include "qbtengine.h"

#include <QDateTime>
#include <QBitArray>
#include <QCoreApplication>
#include <QDir>
#include <QFuture>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryFile>
#include <QUrl>

#include <utility>

#include "adder.h"
#include "base/bittorrent/addtorrentparams.h"
#include "base/bittorrent/categoryoptions.h"
#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/peeraddress.h"
#include "base/bittorrent/peerinfo.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/bittorrent/sharelimits.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/torrentinfo.h"
#include "base/bittorrent/trackerentry.h"
#include "base/bittorrent/trackerentrystatus.h"
#include "base/exceptions.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/net/geoipmanager.h"
#include "base/net/portforwarder.h"
#include "base/net/reverseresolution.h"
#include "base/net/proxyconfigurationmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/rss/rss_autodownloader.h"
#include "base/rss/rss_session.h"
#include "base/search/searchpluginmanager.h"
#include "base/settingsstorage.h"
#include "base/tagset.h"
#include "base/torrentfileswatcher.h"
#include "base/utils/fs.h"
#include "base/types.h"
#include "base/utils/os.h"
#include "host.h"
#include "options.h"
#include "qbtfeeds.h"
#include "takeover.h"
#include "threads.h"
#include "qbtfinder.h"

using namespace Qt::Literals;
using BitTorrent::TorrentState;
using State = Torrent::State;

namespace
{
    State plain(const TorrentState state)
    {
        switch (state)
        {
        case TorrentState::ForcedDownloading:
        case TorrentState::Downloading:
            return State::Downloading;
        case TorrentState::ForcedDownloadingMetadata:
        case TorrentState::DownloadingMetadata:
            return State::Metadata;
        case TorrentState::StalledDownloading:
            return State::Stalled;
        // A torrent nobody asks for just now is still offered, so it counts as seeding.
        case TorrentState::ForcedUploading:
        case TorrentState::Uploading:
        case TorrentState::StalledUploading:
            return State::Seeding;
        case TorrentState::CheckingResumeData:
        case TorrentState::CheckingUploading:
        case TorrentState::CheckingDownloading:
            return State::Checking;
        case TorrentState::QueuedDownloading:
        case TorrentState::QueuedUploading:
            return State::Queued;
        case TorrentState::StoppedDownloading:
            return State::Stopped;
        case TorrentState::StoppedUploading:
            return State::Completed;
        case TorrentState::Moving:
            return State::Moving;
        case TorrentState::MissingFiles:
        case TorrentState::Error:
        case TorrentState::Unknown:
            break;
        }
        return State::Error;
    }

    /** The engine ends the whole program without a word to the user when it cannot make its folders, so that is tried before. */
    void makeFolders(const QString &profile, const QString &configuration)
    {
        QStringList folders;
        if (!profile.isEmpty())
        {
            const QString own = profile + u'/' + QCoreApplication::applicationName() + (configuration.isEmpty() ? QString() : u'_' + configuration);
            folders = {own + u"/cache"_s, own + u"/config"_s, own + u"/data"_s};
        }
        else if (configuration.isEmpty())
        {
            folders = {QStandardPaths::writableLocation(QStandardPaths::CacheLocation), QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)};
        }
        for (const QString &folder : std::as_const(folders))
        {
            if (!QDir().mkpath(folder))
                throw std::runtime_error(QbtEngine::tr("Cannot write into the folder %1").arg(QDir::toNativeSeparators(folder)).toStdString());
        }
    }
}

QbtEngine::QbtEngine(const QString &profile, const QString &configuration, QObject *parent)
    : Engine(parent)
{
    waitForThreadsOfLibtorrent();
    makeFolders(profile, configuration);
    // The order is the one of qBittorrent's own Application.
    qRegisterMetaType<Log::Msg>("Log::Msg");
    qRegisterMetaType<Log::Peer>("Log::Peer");
    Logger::initInstance();
    Profile::initInstance(Path(profile), configuration, false);

    // Two engines on the same files would spoil them.
    const QString folder = Profile::instance()->location(SpecialFolder::Config).data();
    m_folder = folder;
    QDir().mkpath(folder);
    m_lock = std::make_unique<QLockFile>(lockOf(folder));
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(100))
    {
        const bool taken = m_lock->error() == QLockFile::LockFailedError;
        qint64 process = 0;
        QString computer;
        QString program;
        if (m_lock->getLockInfo(&process, &computer, &program) && computer == QSysInfo::machineHostName())
            computer.clear();
        m_lock.reset();
        Profile::freeInstance();
        Logger::freeInstance();
        if (taken)
            throw AlreadyRunning(folder, computer);
        throw std::runtime_error(tr("Cannot write into the folder %1").arg(QDir::toNativeSeparators(folder)).toStdString());
    }

    SettingsStorage::initInstance();
    Preferences::initInstance();
    // The kind of settings this engine writes, as qBittorrent itself numbers it: MIGRATION_VERSION in its app/upgrade.cpp.
    // A later engine can tell by it what has to be brought up to date.
    if (const QString key = u"Meta/MigrationVersion"_s; !SettingsStorage::instance()->hasKey(key))
        SettingsStorage::instance()->storeValue(key, 12);
    // Without a window of its own the engine would think of a server: a web interface for everybody, and a queue.
    for (const QString &key : {u"BitTorrent/Session/QueueingSystemEnabled"_s, u"WebUI/Enabled"_s})
    {
        if (!SettingsStorage::instance()->hasKey(key))
            SettingsStorage::instance()->storeValue(key, false);
    }
    Net::ProxyConfigurationManager::initInstance();
    Net::DownloadManager::initInstance();
    connect(&m_writing, &QTimer::timeout, this, &Engine::journalChanged);
    m_writing.setSingleShot(true);
    m_writing.setInterval(500);
    const auto written = [this] { if (!m_writing.isActive()) m_writing.start(); };
    connect(Logger::instance(), &Logger::newLogMessage, this, written);
    connect(Logger::instance(), &Logger::newLogPeer, this, written);
    m_host = new Host; // before the session, whose first words belong into the log
    if (const QString wrong = TakeOver::carryOut(); !wrong.isEmpty())
        QTimer::singleShot(0, this, [this, wrong] { emit failed(tr("Not everything was taken over from qBittorrent: %1").arg(wrong)); });
    try
    {
        BitTorrent::Session::initInstance();
    }
    catch (const Exception &problem) // which is not one of the standard library
    {
        throw std::runtime_error(problem.message().toStdString());
    }

    // Changes come in flocks; the window hears of them together.
    m_showing.setSingleShot(true);
    m_showing.setInterval(50);
    connect(&m_showing, &QTimer::timeout, this, [this] { show(m_all); });

    const auto *session = BitTorrent::Session::instance();
    connect(session, &BitTorrent::Session::torrentsLoaded, this, [this](const QList<BitTorrent::Torrent *> &torrents)
    {
        for (const BitTorrent::Torrent *torrent : torrents)
            note(torrent);
    });
    connect(session, &BitTorrent::Session::torrentsUpdated, this, [this](const QList<BitTorrent::Torrent *> &torrents)
    {
        for (const BitTorrent::Torrent *torrent : torrents)
            note(torrent);
    });
    connect(session, &BitTorrent::Session::torrentAdded, this, [this](const BitTorrent::Torrent *torrent)
    {
        note(torrent);
        emit added(torrent->name());
    });
    connect(session, &BitTorrent::Session::torrentStopped, this, &QbtEngine::note);
    connect(session, &BitTorrent::Session::torrentStarted, this, &QbtEngine::note);
    connect(session, &BitTorrent::Session::torrentFinished, this, [this](const BitTorrent::Torrent *torrent)
    {
        note(torrent);
        emit finished(torrent->name());
    });
    connect(session, &BitTorrent::Session::paused, this, &QbtEngine::modeChanged);
    connect(session, &BitTorrent::Session::resumed, this, &QbtEngine::modeChanged);
    connect(session, &BitTorrent::Session::speedLimitModeChanged, this, &QbtEngine::modeChanged);
    connect(session, &BitTorrent::Session::trackersAdded, this, &QbtEngine::noteTrackers);
    connect(session, &BitTorrent::Session::trackersRemoved, this, &QbtEngine::noteTrackers);
    connect(session, &BitTorrent::Session::trackersReset, this, &QbtEngine::noteTrackers);
    connect(session, &BitTorrent::Session::trackerEntryStatusesUpdated, this, &QbtEngine::noteTrackers);
    connect(session, &BitTorrent::Session::torrentSavePathChanged, this, &QbtEngine::note);
    m_measuring.setInterval(1000);
    connect(&m_measuring, &QTimer::timeout, this, [this, session]
    {
        const BitTorrent::SessionStatus &now = session->status();
        speeds()->add({float(now.downloadRate), float(now.uploadRate), float(now.payloadDownloadRate), float(now.payloadUploadRate)
            , float(now.ipOverheadDownloadRate), float(now.ipOverheadUploadRate), float(now.dhtDownloadRate), float(now.dhtUploadRate)
            , float(now.trackerDownloadRate), float(now.trackerUploadRate)});
    });
    m_measuring.start();
    connect(session, &BitTorrent::Session::metadataDownloaded, this, &QbtEngine::metadataCame);
    connect(session, &BitTorrent::Session::torrentTagAdded, this, &QbtEngine::note);
    connect(session, &BitTorrent::Session::torrentTagRemoved, this, &QbtEngine::note);
    for (const auto signal : {&BitTorrent::Session::categoryAdded, &BitTorrent::Session::categoryRemoved})
        connect(session, signal, this, &QbtEngine::showSoon);
    for (const auto signal : {&BitTorrent::Session::tagAdded, &BitTorrent::Session::tagRemoved})
        connect(session, signal, this, &QbtEngine::showSoon);
    connect(session, &BitTorrent::Session::torrentFinishedChecking, this, &QbtEngine::note);
    connect(session, &BitTorrent::Session::torrentMetadataReceived, this, &QbtEngine::note);
    connect(session, &BitTorrent::Session::torrentCategoryChanged, this, &QbtEngine::note);
    connect(session, &BitTorrent::Session::torrentAboutToBeRemoved, this, &QbtEngine::forget);
    connect(session, &BitTorrent::Session::torrentIOError, this, [this](const BitTorrent::Torrent *torrent, const QString &message)
    {
        emit failed(u"%1: %2"_s.arg(torrent->name(), message));
    });

    if (session->isRestored())
        restored();
    else
        connect(session, &BitTorrent::Session::restored, this, &QbtEngine::restored);
}

QbtEngine::~QbtEngine()
{
    end();
}

void QbtEngine::end()
{
    if (!m_lock)
        return;
    m_showing.stop();
    m_measuring.stop();
    m_writing.stop();
    if (auto *session = BitTorrent::Session::instance())
        session->disconnect(this);
    stopMaking();
    m_host->end();
    delete std::exchange(m_finder, nullptr);
    delete std::exchange(m_feeds, nullptr);
    SearchPluginManager::freeInstance();
    Application::endRss();
    TorrentFilesWatcher::freeInstance();
    delete std::exchange(m_adding, nullptr);
    BitTorrent::Session::freeInstance();
    Net::ReverseResolution::freeInstance();
    Net::GeoIPManager::freeInstance();
    Net::DownloadManager::freeInstance();
    Net::ProxyConfigurationManager::freeInstance();
    delete std::exchange(m_host, nullptr); // it keeps settings and writes the log until here
    Preferences::freeInstance();
    SettingsStorage::freeInstance();
    Logger::freeInstance();
    Profile::freeInstance();
    m_lock.reset();
    if (!m_switchOff.isEmpty())
        Utils::OS::shutdownComputer(m_switchOff == u"reboot" ? ShutdownDialogAction::Reboot : ShutdownDialogAction::Shutdown);
}

void QbtEngine::restored()
{
    m_adding = new Adder(m_host, BitTorrent::Session::instance(), this);
    connect(m_adding, &AddTorrentManager::torrentAdded, this, [this](const QString &source) { m_again.remove(source); });
    connect(m_adding, &AddTorrentManager::addTorrentFailed, this, [this](const QString &source, const QString &reason)
    {
        if (!tryAgain(source))
            emit failed(tr("Could not add %1: %2").arg(source, reason));
    });
    connect(m_adding, &AddTorrentManager::duplicateTorrentDetected, this, [this](const QString &, const BitTorrent::Torrent *torrent, const QString &)
    {
        if (!m_second)
            emit failed(tr("%1 is already in the list").arg(torrent->name()));
    });
    Net::GeoIPManager::initInstance();
    Net::ReverseResolution::initInstance();
    TorrentFilesWatcher::initInstance();
    m_host->begin(m_adding);
    connect(m_host, &Host::allDone, this, &Engine::allDone);
    connect(m_host, &Host::webProblem, this, [this](const QString &why) { emit failed(tr("The web interface does not work: %1").arg(why)); });
    connect(m_host, &Host::moreInside, this, [this](const BitTorrent::Torrent *torrent)
    {
        note(torrent);
        const PathList files = torrent->filePaths();
        emit moreInside(m_all.at(m_places.value(torrent)).id, torrent->name(), int(std::ranges::count_if(files, [](const Path &file) { return file.hasExtension(u".torrent"_s); })));
    });
    Application::beginRss(m_host);
    Q_INIT_RESOURCE(searchengine); // the program that runs the plugins
    m_feeds = new QbtFeeds(this);
    m_finder = new QbtFinder(this);
    show(m_all);
    setReady();
}

void QbtEngine::showSoon()
{
    if (!m_showing.isActive())
        m_showing.start();
}

void QbtEngine::note(const BitTorrent::Torrent *torrent)
{
    const auto place = m_places.constFind(torrent);
    if (place != m_places.cend())
    {
        m_all[*place] = describe(torrent, m_all.at(*place));
    }
    else
    {
        m_places.insert(torrent, m_all.size());
        const auto namesChanged = [this, torrent] { if (find(currentId()) == torrent) readFilesAgain(); };
        connect(torrent, &BitTorrent::TorrentContentHandler::fileRenamed, this, namesChanged);
        connect(torrent, &BitTorrent::TorrentContentHandler::folderRenamed, this, namesChanged);
        m_handles.append(torrent);
        Torrent fresh;
        fresh.id = m_nextId++;
        lookAtTrackers(torrent, fresh);
        m_all.append(describe(torrent, fresh));
    }
    showSoon();
}

void QbtEngine::forget(const BitTorrent::Torrent *torrent)
{
    const auto place = m_places.constFind(torrent);
    if (place == m_places.cend())
        return;
    // The last one takes the place that gets free; the order here does not matter.
    const qsizetype free = *place;
    m_places.erase(place);
    const qsizetype last = m_all.size() - 1;
    if (free != last)
    {
        m_all[free] = m_all.at(last);
        m_handles[free] = m_handles.at(last);
        m_places[m_handles.at(free)] = free;
    }
    m_handles.removeLast();
    m_all.removeLast();
    showSoon();
}

void QbtEngine::lookAtTrackers(const BitTorrent::Torrent *torrent, Torrent &result)
{
    using enum BitTorrent::TrackerEndpointState;
    result.trackers.clear();
    result.trackerTrouble = 0;
    for (const BitTorrent::TrackerEntryStatus &tracker : torrent->trackers())
    {
        const QString host = QUrl(tracker.url).host();
        if (const QString name = host.isEmpty() ? tracker.url : host; !result.trackers.contains(name))
            result.trackers.append(name);
        if (tracker.state == TrackerError)
            result.trackerTrouble |= Torrent::TrackerError;
        else if (tracker.state == NotWorking || tracker.state == Unreachable)
            result.trackerTrouble |= Torrent::TrackerUnreachable;
        else if (tracker.state == Working && !tracker.message.isEmpty())
            result.trackerTrouble |= Torrent::TrackerWarning;
    }
}

void QbtEngine::noteTrackers(const BitTorrent::Torrent *torrent)
{
    const auto place = m_places.constFind(torrent);
    if (place == m_places.cend())
        return;
    lookAtTrackers(torrent, m_all[*place]);
    showSoon();
}

Torrent QbtEngine::describe(const BitTorrent::Torrent *torrent, const Torrent &before) const
{
    // Trackers seldom change and have a signal of their own.
    Torrent result = before;
    result.name = torrent->name();
    result.category = torrent->category();
    result.tags.clear();
    for (const Tag &tag : torrent->tags())
        result.tags.append(tag.toString());
    result.state = plain(torrent->state());
    result.size = std::max<qint64>(0, torrent->wantedSize());
    result.progress = torrent->progress();
    result.down = torrent->downloadPayloadRate();
    result.up = torrent->uploadPayloadRate();
    result.seeds = torrent->seedsCount();
    result.peers = torrent->leechsCount();
    result.ratio = torrent->realRatio();
    const auto seconds = [](const QDateTime &time) { return time.isValid() ? std::max<qint64>(0, time.toSecsSinceEpoch()) : 0; };
    result.added = seconds(torrent->addedTime());
    result.seedsAll = torrent->totalSeedsCount();
    result.peersAll = torrent->totalLeechersCount();
    result.queue = std::max(0, torrent->queuePosition() + 1);
    result.popularity = torrent->popularity();
    result.created = seconds(torrent->creationDate());
    result.finished = seconds(torrent->completedTime());
    result.tracker = torrent->currentTracker();
    result.downLimit = std::max(0, torrent->downloadLimit());
    result.upLimit = std::max(0, torrent->uploadLimit());
    result.downloaded = torrent->totalDownload();
    result.uploaded = torrent->totalUpload();
    result.sessionDown = torrent->totalPayloadDownload();
    result.sessionUp = torrent->totalPayloadUpload();
    result.remaining = std::max<qint64>(0, torrent->remainingSize());
    result.timeActive = torrent->activeTime();
    result.folder = torrent->savePath().toString();
    result.unfinishedFolder = torrent->downloadPath().toString();
    result.have = std::max<qint64>(0, torrent->completedSize());
    result.ratioLimit = torrent->effectiveShareLimits().ratioLimit;
    result.seenComplete = seconds(torrent->lastSeenComplete());
    result.sinceActivity = torrent->timeSinceActivity();
    result.totalSize = std::max<qint64>(0, torrent->totalSize());
    result.availability = torrent->distributedCopies();
    result.reannounce = torrent->nextAnnounce();
    result.isPrivate = torrent->isPrivate();
    if (result.hashV1.isEmpty() || result.hashV2.isEmpty()) // a link may know only one of them
    {
        const BitTorrent::InfoHash hash = torrent->infoHash();
        result.hashV1 = hash.v1().isValid() ? hash.v1().toString() : QString();
        result.hashV2 = hash.v2().isValid() ? hash.v2().toString() : QString();
    }
    return result;
}

QList<BitTorrent::Torrent *> QbtEngine::selectedTorrents() const
{
    const QList<int> ids = selectedIds();
    const QSet<int> wanted {ids.cbegin(), ids.cend()};
    QList<BitTorrent::Torrent *> result;
    for (BitTorrent::Torrent *torrent : BitTorrent::Session::instance()->torrents())
    {
        const auto place = m_places.constFind(torrent);
        if (place != m_places.cend() && wanted.contains(m_all.at(*place).id))
            result.append(torrent);
    }
    return result;
}

void QbtEngine::add(const QString &source, const QVariantMap &options)
{
    if (const QString trimmed = source.trimmed(); m_adding && !trimmed.isEmpty())
        m_adding->addTorrent(trimmed, paramsOf(options));
}

void QbtEngine::startSelected()
{
    for (BitTorrent::Torrent *torrent : selectedTorrents())
        torrent->start();
}

void QbtEngine::stopSelected()
{
    for (BitTorrent::Torrent *torrent : selectedTorrents())
        torrent->stop();
}

void QbtEngine::removeSelected(const bool withFiles)
{
    const auto option = withFiles ? BitTorrent::TorrentRemoveOption::RemoveContent : BitTorrent::TorrentRemoveOption::KeepContent;
    for (const BitTorrent::Torrent *torrent : selectedTorrents())
        BitTorrent::Session::instance()->removeTorrent(torrent->id(), option);
}

const BitTorrent::Torrent *QbtEngine::find(const int id) const
{
    const auto found = std::ranges::find(m_all, id, &Torrent::id);
    return found == m_all.cend() ? nullptr : m_handles.at(found - m_all.cbegin());
}

QVariantMap QbtEngine::moreDetails(const int id) const
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent)
        return {};
    const int most = torrent->connectionsLimit();
    return {{u"problem"_s, torrent->error()}, {u"comment"_s, torrent->comment()}, {u"creator"_s, torrent->creator()}
        , {u"connections"_s, u"%1 (%2)"_s.arg(torrent->connectionsCount()).arg(most > 0 && most < 0xFFFFFF ? QString::number(most) : u"∞"_s)}
        , {u"wasted"_s, TorrentModel::bytes(torrent->wastedSize())}
        , {u"pieces"_s, torrent->hasMetadata() ? u"%1 × %2 (%3)"_s.arg(torrent->piecesCount()).arg(TorrentModel::bytes(torrent->pieceLength())).arg(torrent->piecesHave()) : QString()}};
}

QList<TorrentFile> QbtEngine::filesOf(const int id) const
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent || !torrent->hasMetadata())
        return {};
    QList<TorrentFile> files;
    files.reserve(torrent->filesCount());
    for (int file = 0; file < torrent->filesCount(); ++file)
        files.append({torrent->filePath(file).data(), torrent->fileSize(file)});
    return files;
}

QList<TorrentFileState> QbtEngine::fileStatesOf(const int id) const
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent || !torrent->hasMetadata())
        return {};
    const QList<BitTorrent::DownloadPriority> priorities = torrent->filePriorities();
    const QList<qreal> progress = torrent->filesProgress();
    QList<TorrentFileState> states;
    states.reserve(priorities.size());
    for (qsizetype file = 0; file < priorities.size(); ++file)
        states.append({progress.value(file), int(priorities.at(file))});
    return states;
}

void QbtEngine::setFilePriority(const int id, const QList<int> &files, const int priority)
{
    const BitTorrent::Torrent *known = find(id);
    BitTorrent::Torrent *torrent = known ? BitTorrent::Session::instance()->getTorrent(known->id()) : nullptr;
    if (!torrent || !torrent->hasMetadata() || !BitTorrent::isValidDownloadPriority(BitTorrent::DownloadPriority(priority)))
        return;
    QList<BitTorrent::DownloadPriority> priorities = torrent->filePriorities();
    for (const int file : files)
    {
        if (file >= 0 && file < priorities.size())
            priorities[file] = BitTorrent::DownloadPriority(priority);
    }
    torrent->prioritizeFiles(priorities);
    note(torrent);
}

void QbtEngine::changeSelected(const std::function<void (BitTorrent::Torrent *)> &change)
{
    for (BitTorrent::Torrent *torrent : selectedTorrents())
    {
        change(torrent);
        note(torrent);
    }
}

void QbtEngine::act(const Engine::Action action)
{
    auto *session = BitTorrent::Session::instance();
    QList<BitTorrent::TorrentID> ids;
    for (const BitTorrent::Torrent *torrent : selectedTorrents())
        ids.append(torrent->id());
    switch (action)
    {
    case ForceStart: return changeSelected([](BitTorrent::Torrent *torrent) { torrent->start(BitTorrent::TorrentOperatingMode::Forced); });
    case Recheck: return changeSelected([](BitTorrent::Torrent *torrent) { torrent->forceRecheck(); });
    case Reannounce: return changeSelected([](BitTorrent::Torrent *torrent) { torrent->forceReannounce(); });
    case QueueTop: return session->topTorrentsQueuePos(ids);
    case QueueUp: return session->increaseTorrentsQueuePos(ids);
    case QueueDown: return session->decreaseTorrentsQueuePos(ids);
    case QueueBottom: return session->bottomTorrentsQueuePos(ids);
    }
}

QVariantMap QbtEngine::optionsOfSelected() const
{
    const QList<BitTorrent::Torrent *> chosen = selectedTorrents();
    const auto *session = BitTorrent::Session::instance();
    const auto some = [&](const auto &has)
    {
        const auto count = std::ranges::count_if(chosen, has);
        return count == 0 ? 0 : count == chosen.size() ? 2 : 1;
    };
    QVariantMap tags;
    for (const Tag &tag : session->tags())
        tags.insert(tag.toString(), some([&](const BitTorrent::Torrent *torrent) { return torrent->hasTag(tag); }));
    QVariantMap result {{u"tags"_s, tags}, {u"queueing"_s, session->isQueueingSystemEnabled()}
        , {u"metadata"_s, some([](const BitTorrent::Torrent *torrent) { return torrent->hasMetadata(); }) == 2}
        , {u"sequential"_s, some([](const BitTorrent::Torrent *torrent) { return torrent->isSequentialDownload(); })}
        , {u"firstLast"_s, some([](const BitTorrent::Torrent *torrent) { return torrent->hasFirstLastPiecePriority(); })}
        , {u"superSeeding"_s, some([](const BitTorrent::Torrent *torrent) { return torrent->superSeeding(); })}
        , {u"managed"_s, some([](const BitTorrent::Torrent *torrent) { return torrent->isAutoTMMEnabled(); })}};
    if (!chosen.isEmpty() && std::ranges::all_of(chosen, [&](const BitTorrent::Torrent *torrent) { return torrent->category() == chosen.first()->category(); }))
        result.insert(u"category"_s, chosen.first()->category());
    return result;
}

void QbtEngine::setOption(const QString &name, const bool on)
{
    changeSelected([&](BitTorrent::Torrent *torrent)
    {
        if (name == u"sequential")
            torrent->setSequentialDownload(on);
        else if (name == u"firstLast")
            torrent->setFirstLastPiecePriority(on);
        else if (name == u"superSeeding")
            torrent->setSuperSeeding(on);
        else if (name == u"managed")
            torrent->setAutoTMMEnabled(on);
    });
}

void QbtEngine::rename(const QString &name)
{
    const int row = selection()->currentRow();
    const BitTorrent::Torrent *known = row < 0 ? nullptr : find(torrents()->at(row).id);
    BitTorrent::Torrent *torrent = known ? BitTorrent::Session::instance()->getTorrent(known->id()) : nullptr;
    if (!torrent || name.trimmed().isEmpty())
        return;
    torrent->setName(name.trimmed());
    note(torrent);
}

void QbtEngine::moveTo(const QString &folder)
{
    if (!QFileInfo(folder).isDir())
    {
        emit failed(tr("There is no such folder: %1").arg(folder));
        return;
    }
    changeSelected([&](BitTorrent::Torrent *torrent)
    {
        torrent->setAutoTMMEnabled(false); // or it would go back to the folder of its category
        torrent->setSavePath(Path(folder));
    });
}

void QbtEngine::setCategory(const QString &name)
{
    changeSelected([&](BitTorrent::Torrent *torrent) { torrent->setCategory(name); });
}

void QbtEngine::setTag(const QString &name, const bool on)
{
    changeSelected([&](BitTorrent::Torrent *torrent) { on ? torrent->addTag(Tag(name)) : torrent->removeTag(Tag(name)); });
}

void QbtEngine::exportTo(const QString &folder)
{
    changeSelected([&](const BitTorrent::Torrent *torrent)
    {
        // Two torrents may have the same name, and nothing that is there already is written over.
        const Path base = Path(folder) / Path(Utils::Fs::toValidFileName(torrent->name()));
        Path file = base + u".torrent"_s;
        for (int number = 1; file.exists(); ++number)
            file = base + u" (%1).torrent"_s.arg(number);
        if (const auto result = torrent->exportToFile(file); !result)
            emit failed(tr("Could not save %1: %2").arg(file.toString(), result.error()));
    });
}

void QbtEngine::removeCategory(const QString &name) { BitTorrent::Session::instance()->removeCategory(name); }

QString QbtEngine::addTag(const QString &name)
{
    const Tag tag {name.trimmed()};
    if (!tag.isValid())
        return tr("A tag cannot be called so: %1").arg(name);
    BitTorrent::Session::instance()->addTag(tag);
    return {};
}

void QbtEngine::removeTag(const QString &name) { BitTorrent::Session::instance()->removeTag(Tag(name)); }
bool QbtEngine::isPaused() const { return BitTorrent::Session::instance()->isPaused(); }

void QbtEngine::setPaused(const bool paused)
{
    paused ? BitTorrent::Session::instance()->pause() : BitTorrent::Session::instance()->resume();
}

bool QbtEngine::isSlow() const { return BitTorrent::Session::instance()->isAltGlobalSpeedLimitEnabled(); }
void QbtEngine::setSlow(const bool slow) { BitTorrent::Session::instance()->setAltGlobalSpeedLimitEnabled(slow); }

QStringList QbtEngine::categoryNames() const { return BitTorrent::Session::instance()->categories(); }

QStringList QbtEngine::tagNames() const
{
    QStringList names;
    for (const Tag &tag : BitTorrent::Session::instance()->tags())
        names.append(tag.toString());
    return names;
}

QString QbtEngine::textOf(const int id, const QString &what) const
{
    const BitTorrent::Torrent *torrent = find(id);
    return !torrent ? QString() : what == u"magnet" ? torrent->createMagnetURI() : torrent->id().toString();
}

QString QbtEngine::contentOf(const int id) const
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent)
        return {};
    // A single file still on its way has another name or lies elsewhere.
    const Path content = torrent->contentPath();
    return (content.isEmpty() ? torrent->actualStorageLocation() / Path(u"."_s) : content).data();
}

BitTorrent::Torrent *QbtEngine::current() const
{
    const BitTorrent::Torrent *known = find(currentId());
    return known ? BitTorrent::Session::instance()->getTorrent(known->id()) : nullptr;
}

void QbtEngine::askFor(const int id, const QString &kind)
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent)
        return;
    if (kind == u"trackers")
    {
        tell(id, kind, trackerLines(torrent));
    }
    else if (kind == u"webSeeds")
    {
        QVariantList lines;
        for (const QUrl &url : torrent->urlSeeds())
            lines.append(line(url.toString(), {url.toString()}, {url.toString()}));
        tell(id, kind, lines);
    }
    else if (kind == u"peers")
    {
        // The torrent may be gone when the answer comes, so only the answer is used.
        const PathList files = torrent->hasMetadata() ? torrent->filePaths() : PathList();
        const BitTorrent::TorrentInfo info = torrent->info();
        torrent->fetchPeerInfo().then(this, [=, this](const QList<BitTorrent::PeerInfo> &peers)
        {
            QVariantList lines;
            for (const BitTorrent::PeerInfo &peer : peers)
            {
                const BitTorrent::PeerAddress address = peer.address();
                const bool hidden = address.ip.isNull();
                const QString name = hidden ? peer.I2PAddress() : address.ip.toString();
                QStringList loading;
                if (const int piece = peer.downloadingPieceIndex(); piece >= 0 && info.isValid() && piece < info.piecesCount())
                {
                    for (const int file : info.fileIndicesForPiece(piece))
                        loading.append(files.value(file).filename());
                }
                lines.append(line(hidden ? name : address.toString()
                    , {name, hidden ? QString() : QString::number(address.port), peer.connectionType(), peer.flags(), peer.client(), TorrentModel::percent(peer.progress())
                        , TorrentModel::speed(peer.payloadDownSpeed()), TorrentModel::speed(peer.payloadUpSpeed()), TorrentModel::bytes(peer.totalDownload()), TorrentModel::bytes(peer.totalUpload())
                        , TorrentModel::percent(peer.relevance()), loading.join(u", "_s)}
                    , {name, address.port, peer.connectionType(), peer.flags(), peer.client(), peer.progress(), peer.payloadDownSpeed(), peer.payloadUpSpeed()
                        , peer.totalDownload(), peer.totalUpload(), peer.relevance(), loading.join(u", "_s)}
                    , hidden));
            }
            tell(id, u"peers"_s, lines);
        });
    }
    else if (kind == u"pieces" && torrent->hasMetadata())
    {
        const QBitArray have = torrent->pieces();
        const auto values = [have](const QBitArray &loading)
        {
            QList<float> result(have.size());
            for (qsizetype piece = 0; piece < have.size(); ++piece)
                result[piece] = have.testBit(piece) ? 1 : piece < loading.size() && loading.testBit(piece) ? -1 : 0;
            return result;
        };
        // A stopped torrent has nobody to ask about.
        if (torrent->isStopped() || torrent->isFinished())
        {
            tellPieces(id, values({}), {});
            return;
        }
        const QFuture<QList<int>> spread = torrent->fetchPieceAvailability();
        torrent->fetchDownloadingPieces().then(this, [=, this](const QBitArray &loading)
        {
            QFuture<QList<int>>(spread).then(this, [=, this](const QList<int> &counts) { tellPieces(id, values(loading), {counts.cbegin(), counts.cend()}); });
        });
    }
}

QVariantList QbtEngine::trackerLines(const BitTorrent::Torrent *torrent) const
{
    const auto *session = BitTorrent::Session::instance();
    QVariantList lines;
    const auto own = [&](const QString &name, const bool on, const bool offHere)
    {
        const QString state = torrent->isPrivate() ? tr("Off, as the torrent is private") : !on ? tr("Off") : offHere ? tr("Off for this torrent") : tr("On");
        lines.append(line(name, {name, {}, state}, {name, -1, state}, true));
    };
    own(u"DHT"_s, session->isDHTEnabled(), torrent->isDHTDisabled());
    own(u"PeX"_s, session->isPeXEnabled(), torrent->isPEXDisabled());
    own(u"LSD"_s, session->isLSDEnabled(), torrent->isLSDDisabled());

    using BitTorrent::TrackerEndpointState;
    const auto now = BitTorrent::AnnounceTimePoint::clock::now();
    const auto count = [](const int number) { return number < 0 ? QString() : QString::number(number); };
    const auto left = [&](const BitTorrent::AnnounceTimePoint &then) { return std::max<qint64>(0, std::chrono::duration_cast<std::chrono::seconds>(then - now).count()); };
    for (const BitTorrent::TrackerEntryStatus &tracker : torrent->trackers())
    {
        const QString state = tracker.isUpdating ? tr("Asking") : tracker.state == TrackerEndpointState::Working ? tr("Works")
            : tracker.state == TrackerEndpointState::NotContacted ? tr("Not asked yet") : tracker.state == TrackerEndpointState::TrackerError ? tr("Tells of an error")
            : tracker.state == TrackerEndpointState::Unreachable ? tr("Cannot be reached") : tr("Does not work");
        const qint64 next = left(tracker.nextAnnounceTime);
        const qint64 least = left(tracker.minAnnounceTime);
        lines.append(line(tracker.url, {tracker.url, QString::number(tracker.tier), state, count(tracker.numPeers), count(tracker.numSeeds), count(tracker.numLeeches), count(tracker.numDownloaded)
                , tracker.message, TorrentModel::duration(next), TorrentModel::duration(least)}
            , {tracker.url, tracker.tier, state, tracker.numPeers, tracker.numSeeds, tracker.numLeeches, tracker.numDownloaded, tracker.message, next, least}));
    }
    return lines;
}

namespace
{
    QStringList linesOf(const QString &text)
    {
        QStringList lines;
        for (const QString &one : text.split(u'\n'))
        {
            if (const QString trimmed = one.trimmed(); !trimmed.isEmpty())
                lines.append(trimmed);
        }
        return lines;
    }

    QString wrongAddress(const QString &text, const QStringList &schemes)
    {
        for (const QString &one : linesOf(text))
        {
            const QUrl url {one, QUrl::StrictMode};
            if (!url.isValid() || url.host().isEmpty() || !schemes.contains(url.scheme().toLower()))
                return one;
        }
        return {};
    }

    const QStringList trackerSchemes {u"udp"_s, u"http"_s, u"https"_s, u"ws"_s, u"wss"_s};
}

QString QbtEngine::addLines(const QString &kind, const QString &text)
{
    if (kind == u"trackers")
    {
        if (const QString wrong = wrongAddress(text, trackerSchemes); !wrong.isEmpty())
            return tr("This is not the address of a tracker: %1").arg(wrong);
        for (BitTorrent::Torrent *torrent : selectedTorrents())
            torrent->addTrackers(BitTorrent::parseTrackerEntries(text));
    }
    else if (kind == u"webSeeds")
    {
        if (const QString wrong = wrongAddress(text, {u"http"_s, u"https"_s}); !wrong.isEmpty())
            return tr("This is not the address of a web seed: %1").arg(wrong);
        QList<QUrl> urls;
        for (const QString &one : linesOf(text))
            urls.append(QUrl(one));
        for (BitTorrent::Torrent *torrent : selectedTorrents())
            torrent->addUrlSeeds(urls);
    }
    else if (kind == u"peers")
    {
        QList<BitTorrent::PeerAddress> peers;
        for (const QString &one : linesOf(text))
        {
            peers.append(BitTorrent::PeerAddress::parse(one));
            if (peers.last().ip.isNull() || peers.last().port == 0)
                return tr("This is not an address with a port: %1").arg(one);
        }
        for (BitTorrent::Torrent *torrent : selectedTorrents())
        {
            if (torrent->isPrivate())
                return tr("A private torrent takes no other peers: %1").arg(torrent->name());
        }
        for (BitTorrent::Torrent *torrent : selectedTorrents())
        {
            for (const BitTorrent::PeerAddress &peer : std::as_const(peers))
                torrent->connectPeer(peer);
        }
    }
    askFor(currentId(), kind);
    return {};
}

void QbtEngine::removeLines(const QString &kind, const QStringList &ids)
{
    BitTorrent::Torrent *torrent = current();
    if (!torrent)
        return;
    if (kind == u"trackers")
    {
        torrent->removeTrackers(ids);
    }
    else if (kind == u"webSeeds")
    {
        QList<QUrl> urls;
        for (const QUrl &url : torrent->urlSeeds())
        {
            if (ids.contains(url.toString()))
                urls.append(url);
        }
        torrent->removeUrlSeeds(urls);
    }
    else if (kind == u"peers")
    {
        for (const QString &one : ids)
        {
            if (const BitTorrent::PeerAddress peer = BitTorrent::PeerAddress::parse(one); !peer.ip.isNull())
                BitTorrent::Session::instance()->banIP(peer.ip.toString());
        }
    }
    askFor(currentId(), kind);
}

void QbtEngine::askTrackers(const QStringList &ids)
{
    BitTorrent::Torrent *torrent = current();
    if (!torrent)
        return;
    const QList<BitTorrent::TrackerEntryStatus> trackers = torrent->trackers();
    for (int i = 0; i < trackers.size(); ++i)
    {
        if (ids.contains(trackers.at(i).url))
            torrent->forceReannounce(i);
    }
}

QString QbtEngine::trackersText() const
{
    const BitTorrent::Torrent *torrent = current();
    if (!torrent)
        return {};
    QString text;
    int tier = 0;
    for (const BitTorrent::TrackerEntryStatus &tracker : torrent->trackers())
    {
        for (; tier < tracker.tier; ++tier)
            text += u'\n';
        text += tracker.url + u'\n';
    }
    return text;
}

QString QbtEngine::setTrackersText(const QString &text)
{
    if (const QString wrong = wrongAddress(text, trackerSchemes); !wrong.isEmpty())
        return tr("This is not the address of a tracker: %1").arg(wrong);
    if (BitTorrent::Torrent *torrent = current())
        torrent->replaceTrackers(BitTorrent::parseTrackerEntries(text));
    askFor(currentId(), u"trackers"_s);
    return {};
}

QString QbtEngine::freeSpace() const
{
    const qint64 free = BitTorrent::Session::instance()->freeDiskSpace();
    return free < 0 ? QString() : TorrentModel::bytes(free);
}

QString QbtEngine::ownAddress() const
{
    const auto *session = BitTorrent::Session::instance();
    QStringList addresses {session->lastExternalIPv4Address(), session->lastExternalIPv6Address()};
    addresses.removeAll(QString());
    return addresses.join(u", "_s);
}
