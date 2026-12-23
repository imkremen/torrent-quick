#include "qbtengine.h"

#include <stdexcept>

#include <QDateTime>
#include <QDir>

#include "base/addtorrentmanager.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/net/proxyconfigurationmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/settingsstorage.h"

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
    QDir().mkpath(folder);
    m_lock = std::make_unique<QLockFile>(folder + u"/lock"_s);
    m_lock->setStaleLockTime(0);
    if (!m_lock->tryLock(100))
    {
        m_lock.reset();
        Profile::freeInstance();
        Logger::freeInstance();
        throw std::runtime_error("already running");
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
    connect(session, &BitTorrent::Session::torrentFinished, this, &QbtEngine::note);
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
    connect(m_adding, &AddTorrentManager::addTorrentFailed, this, [this](const QString &source, const QString &reason)
    {
        emit failed(tr("Could not add %1: %2").arg(source, reason));
    });
    connect(m_adding, &AddTorrentManager::duplicateTorrentDetected, this, [this](const QString &, const BitTorrent::Torrent *torrent, const QString &)
    {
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

void QbtEngine::add(const QString &source)
{
    if (m_adding && !source.trimmed().isEmpty())
        m_adding->addTorrent(source.trimmed());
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

QVariantList QbtEngine::moreDetails(const int id) const
{
    for (qsizetype place = 0; place < m_all.size(); ++place)
    {
        if (m_all.at(place).id != id)
            continue;
        const BitTorrent::Torrent *torrent = m_handles.at(place);
        QVariantList lines {QStringList {tr("Folder"), torrent->savePath().toString()}, QStringList {tr("Hash"), torrent->id().toString()}};
        if (!torrent->error().isEmpty())
            lines.prepend(QStringList {tr("Problem"), torrent->error()});
        return lines;
    }
    return {};
}
