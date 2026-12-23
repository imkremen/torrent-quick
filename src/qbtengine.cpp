#include "qbtengine.h"

#include <QDateTime>
#include <QDir>
#include <QTemporaryFile>

#include "base/addtorrentmanager.h"
#include "base/bittorrent/addtorrentparams.h"
#include "base/bittorrent/categoryoptions.h"
#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/sharelimits.h"
#include "base/bittorrent/torrent.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/net/portforwarder.h"
#include "base/net/proxyconfigurationmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/settingsstorage.h"
#include "base/tagset.h"
#include "base/utils/fs.h"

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
}

QbtEngine::QbtEngine(const QString &profile, QObject *parent)
    : Engine(parent)
{
    // The order is the one of qBittorrent's own Application.
    qRegisterMetaType<Log::Msg>("Log::Msg");
    qRegisterMetaType<Log::Peer>("Log::Peer");
    Logger::initInstance();
    Profile::initInstance(Path(profile), {}, false);

    // Two engines on the same files would spoil them.
    const QString folder = Profile::instance()->location(SpecialFolder::Config).data();
    m_folder = folder;
    QDir().mkpath(folder);
    m_lock = std::make_unique<QLockFile>(folder + u"/lock"_s);
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(100))
    {
        m_lock.reset();
        Profile::freeInstance();
        Logger::freeInstance();
        throw AlreadyRunning(folder);
    }

    SettingsStorage::initInstance();
    Preferences::initInstance();
    if (const QString queueing = u"BitTorrent/Session/QueueingSystemEnabled"_s; !SettingsStorage::instance()->hasKey(queueing))
        SettingsStorage::instance()->storeValue(queueing, false); // as qBittorrent does for new users
    Net::ProxyConfigurationManager::initInstance();
    Net::DownloadManager::initInstance();
    BitTorrent::Session::initInstance();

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
    connect(session, &BitTorrent::Session::torrentAdded, this, &QbtEngine::note);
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
    if (auto *session = BitTorrent::Session::instance())
        session->disconnect(this);
    delete m_adding;
    BitTorrent::Session::freeInstance();
    Net::DownloadManager::freeInstance();
    Net::ProxyConfigurationManager::freeInstance();
    Preferences::freeInstance();
    SettingsStorage::freeInstance();
    Logger::freeInstance();
    Profile::freeInstance();
}

void QbtEngine::restored()
{
    // The manager keeps the given IApplication for its heirs only; there is none here.
    m_adding = new AddTorrentManager(nullptr, BitTorrent::Session::instance(), this);
    connect(m_adding, &AddTorrentManager::torrentAdded, this, [this](const QString &source, const BitTorrent::Torrent *torrent)
    {
        if (!m_choosing.remove(source))
            return;
        note(torrent);
        letChoose(m_all.at(m_places.value(torrent)).id);
    });
    connect(m_adding, &AddTorrentManager::addTorrentFailed, this, [this](const QString &source, const QString &reason)
    {
        m_choosing.remove(source);
        emit failed(tr("Could not add %1: %2").arg(source, reason));
    });
    connect(m_adding, &AddTorrentManager::duplicateTorrentDetected, this, [this](const QString &source, const BitTorrent::Torrent *torrent, const QString &)
    {
        m_choosing.remove(source);
        emit failed(tr("%1 is already in the list").arg(torrent->name()));
    });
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
        m_all[*place] = describe(torrent, m_all.at(*place).id);
    }
    else
    {
        m_places.insert(torrent, m_all.size());
        m_handles.append(torrent);
        m_all.append(describe(torrent, m_nextId++));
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

Torrent QbtEngine::describe(const BitTorrent::Torrent *torrent, const int id) const
{
    Torrent result;
    result.id = id;
    result.name = torrent->name();
    result.category = torrent->category();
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
    result.added = torrent->addedTime().toSecsSinceEpoch();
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

void QbtEngine::add(const QString &source, const bool choose)
{
    const QString trimmed = source.trimmed();
    if (!m_adding || trimmed.isEmpty())
        return;
    BitTorrent::AddTorrentParams params;
    if (choose)
    {
        // The files are known then; for a torrent file that is at once, for a link when somebody has told them.
        params.stopCondition = BitTorrent::Torrent::StopCondition::MetadataReceived;
        m_choosing.insert(trimmed);
    }
    m_adding->addTorrent(trimmed, params);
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

QVariantList QbtEngine::moreDetails(const int id) const
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent)
        return {};
    QVariantList lines {QStringList {tr("Folder"), torrent->savePath().toString()}, QStringList {tr("Hash"), torrent->id().toString()}};
    if (!torrent->error().isEmpty())
        lines.prepend(QStringList {tr("Problem"), torrent->error()});
    return lines;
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

QVariantMap QbtEngine::settings() const
{
    const auto *session = BitTorrent::Session::instance();
    return {{u"folder"_s, session->savePath().toString()}
        , {u"downloadLimit"_s, session->globalDownloadSpeedLimit() / 1024}, {u"uploadLimit"_s, session->globalUploadSpeedLimit() / 1024}
        , {u"slowDownload"_s, session->altGlobalDownloadSpeedLimit() / 1024}, {u"slowUpload"_s, session->altGlobalUploadSpeedLimit() / 1024}
        , {u"port"_s, session->port()}, {u"forwarding"_s, Net::PortForwarder::instance()->isEnabled()}
        , {u"dht"_s, session->isDHTEnabled()}, {u"pex"_s, session->isPeXEnabled()}, {u"lsd"_s, session->isLSDEnabled()}
        , {u"ratio"_s, std::max(0.0, session->shareLimits().ratioLimit)}
        , {u"active"_s, session->isQueueingSystemEnabled() ? std::max(0, session->maxActiveDownloads()) : 0}};
}

QString QbtEngine::apply(const QVariantMap &settings)
{
    const QString folder = settings.value(u"folder"_s).toString();
    if (!QTemporaryFile(folder + u"/torrent-quick-XXXXXX"_s).open())
        return tr("Nothing can be written into %1").arg(folder);

    const QVariantMap before = this->settings();
    const auto isNew = [&](const QString &name) { return settings.value(name) != before.value(name); };
    auto *session = BitTorrent::Session::instance();
    session->setSavePath(Path(folder));
    session->setGlobalDownloadSpeedLimit(settings.value(u"downloadLimit"_s).toInt() * 1024);
    session->setGlobalUploadSpeedLimit(settings.value(u"uploadLimit"_s).toInt() * 1024);
    session->setAltGlobalDownloadSpeedLimit(settings.value(u"slowDownload"_s).toInt() * 1024);
    session->setAltGlobalUploadSpeedLimit(settings.value(u"slowUpload"_s).toInt() * 1024);
    session->setPort(settings.value(u"port"_s).toInt());
    Net::PortForwarder::instance()->setEnabled(settings.value(u"forwarding"_s).toBool());
    session->setDHTEnabled(settings.value(u"dht"_s).toBool());
    session->setPeXEnabled(settings.value(u"pex"_s).toBool());
    session->setLSDEnabled(settings.value(u"lsd"_s).toBool());
    if (isNew(u"ratio"_s))
    {
        BitTorrent::ShareLimits limits = session->shareLimits();
        const double ratio = settings.value(u"ratio"_s).toDouble();
        limits.ratioLimit = ratio > 0 ? ratio : BitTorrent::NO_RATIO_LIMIT;
        session->setShareLimits(limits);
    }
    if (isNew(u"active"_s))
    {
        const int active = settings.value(u"active"_s).toInt();
        if (active > 0)
        {
            // The engine counts seeding ones too; here only downloads wait for each other.
            session->setMaxActiveDownloads(active);
            session->setMaxActiveUploads(-1);
            session->setMaxActiveTorrents(-1);
        }
        session->setQueueingSystemEnabled(active > 0);
    }
    SettingsStorage::instance()->save();
    return {};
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

QString QbtEngine::putCategory(const QString &name, const QString &folder)
{
    if (!BitTorrent::Session::isValidCategoryName(name) || name.isEmpty())
        return tr("A category cannot be called so: %1").arg(name);
    if (!folder.isEmpty() && !QDir::isAbsolutePath(folder))
        return tr("There is no such folder: %1").arg(folder);
    auto *session = BitTorrent::Session::instance();
    BitTorrent::CategoryOptions options;
    if (session->categories().contains(name))
        options = session->categoryOptions(name);
    options.savePath = Path(folder);
    if (session->categories().contains(name))
        session->setCategoryOptions(name, options);
    else
        session->addCategory(name, options);
    showSoon();
    return {};
}

QString QbtEngine::categoryFolder(const QString &name) const { return BitTorrent::Session::instance()->categoryOptions(name).savePath.toString(); }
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
