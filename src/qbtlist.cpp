#include "qbtlist.h"

#include <QBitArray>
#include <QDateTime>
#include <QFileInfo>
#include <QFuture>
#include <QUrl>

#include "adding.h"
#include "base/bittorrent/categoryoptions.h"
#include "base/bittorrent/infohash.h"
#include "base/bittorrent/peeraddress.h"
#include "base/bittorrent/peerinfo.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/torrentinfo.h"
#include "base/bittorrent/trackerentry.h"
#include "base/bittorrent/trackerentrystatus.h"
#include "base/path.h"
#include "base/tagset.h"
#include "base/utils/fs.h"
#include "options.h"

using namespace Qt::Literals;
using BitTorrent::ShareLimits;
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

void QbtList::begin()
{
    // Changes come in flocks; the window hears of them together.
    m_showing.setSingleShot(true);
    m_showing.setInterval(50);
    connect(&m_showing, &QTimer::timeout, this, [this] { showNow(); });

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
    connect(session, &BitTorrent::Session::torrentStopped, this, &QbtList::note);
    connect(session, &BitTorrent::Session::torrentStarted, this, &QbtList::note);
    connect(session, &BitTorrent::Session::torrentFinished, this, [this](const BitTorrent::Torrent *torrent)
    {
        note(torrent);
        emit finished(torrent->name());
    });
    connect(session, &BitTorrent::Session::trackersAdded, this, &QbtList::noteTrackers);
    connect(session, &BitTorrent::Session::trackersRemoved, this, &QbtList::noteTrackers);
    connect(session, &BitTorrent::Session::trackersReset, this, &QbtList::noteTrackers);
    connect(session, &BitTorrent::Session::trackerEntryStatusesUpdated, this, &QbtList::noteTrackers);
    connect(session, &BitTorrent::Session::torrentSavePathChanged, this, &QbtList::note);
    connect(session, &BitTorrent::Session::torrentTagAdded, this, &QbtList::note);
    connect(session, &BitTorrent::Session::torrentTagRemoved, this, &QbtList::note);
    for (const auto signal : {&BitTorrent::Session::categoryAdded, &BitTorrent::Session::categoryRemoved})
        connect(session, signal, this, &QbtList::showSoon);
    for (const auto signal : {&BitTorrent::Session::tagAdded, &BitTorrent::Session::tagRemoved})
        connect(session, signal, this, &QbtList::showSoon);
    connect(session, &BitTorrent::Session::torrentFinishedChecking, this, &QbtList::note);
    connect(session, &BitTorrent::Session::torrentMetadataReceived, this, &QbtList::note);
    connect(session, &BitTorrent::Session::torrentCategoryChanged, this, &QbtList::note);
    connect(session, &BitTorrent::Session::torrentAboutToBeRemoved, this, &QbtList::forget);
    connect(session, &BitTorrent::Session::torrentIOError, this, [this](const BitTorrent::Torrent *torrent, const QString &message)
    {
        emit failed(u"%1: %2"_s.arg(torrent->name(), message));
    });
}

void QbtList::end()
{
    m_showing.stop();
    BitTorrent::Session::instance()->disconnect(this);
    // Who still looks at a torrent finds none.
    m_places.clear();
    m_handles.clear();
    m_all.clear();
}

int QbtList::idOf(const BitTorrent::Torrent *torrent)
{
    note(torrent);
    return m_all.at(m_places.value(torrent)).id;
}

QVariantMap QbtList::limitsOfSelected() const
{
    const QList<BitTorrent::Torrent *> chosen = selectedTorrents();
    if (chosen.isEmpty())
        return {};
    const BitTorrent::Torrent *first = chosen.first();
    // A key that is missing means: they differ.
    QVariantMap result;
    const auto put = [&](const QString &name, const auto &of)
    {
        const auto value = of(first);
        if (std::ranges::all_of(chosen, [&](const BitTorrent::Torrent *one) { return of(one) == value; }))
        {
            if constexpr (std::is_same_v<std::decay_t<decltype(value)>, ShareLimits>)
                result.insert(name, mapOf(value));
            else
                result.insert(name, value);
        }
    };
    using T = BitTorrent::Torrent;
    put(u"folder"_s, [](const T *one) { return one->savePath().toString(); });
    put(u"unfinishedFolder"_s, [](const T *one) { return one->downloadPath().toString(); });
    put(u"managed"_s, [](const T *one) { return one->isAutoTMMEnabled(); });
    put(u"downLimit"_s, [](const T *one) { return std::max(0, one->downloadLimit()) / 1024; });
    put(u"upLimit"_s, [](const T *one) { return std::max(0, one->uploadLimit()) / 1024; });
    put(u"limits"_s, [](const T *one) { return one->shareLimits(); });
    put(u"dht"_s, [](const T *one) { return !one->isDHTDisabled(); });
    put(u"pex"_s, [](const T *one) { return !one->isPEXDisabled(); });
    put(u"lsd"_s, [](const T *one) { return !one->isLSDDisabled(); });
    put(u"comment"_s, [](const T *one) { return one->comment(); });
    result.insert(u"private"_s, std::ranges::all_of(chosen, [](const T *one) { return one->isPrivate(); }));
    return result;
}

QString QbtList::setLimits(const QVariantMap &limits)
{
    if (const QString wrong = Adding::wrongFolder(limits); !wrong.isEmpty())
        return wrong;
    changeSelected([&](BitTorrent::Torrent *torrent)
    {
        const auto with = [&](const QString &name, const auto &use) { if (limits.contains(name)) use(limits.value(name)); };
        with(u"managed"_s, [&](const QVariant &value) { torrent->setAutoTMMEnabled(value.toBool()); });
        if (!torrent->isAutoTMMEnabled())
        {
            with(u"folder"_s, [&](const QVariant &value) { if (!value.toString().trimmed().isEmpty()) torrent->setSavePath(Path(value.toString().trimmed())); });
            with(u"unfinishedFolder"_s, [&](const QVariant &value) { torrent->setDownloadPath(Path(value.toString().trimmed())); });
        }
        with(u"downLimit"_s, [&](const QVariant &value) { torrent->setDownloadLimit(value.toInt() * 1024); });
        with(u"upLimit"_s, [&](const QVariant &value) { torrent->setUploadLimit(value.toInt() * 1024); });
        with(u"limits"_s, [&](const QVariant &value) { torrent->setShareLimits(limitsOf(value.toMap())); });
        with(u"comment"_s, [&](const QVariant &value) { torrent->setComment(value.toString()); });
        if (!torrent->isPrivate())
        {
            with(u"dht"_s, [&](const QVariant &value) { torrent->setDHTDisabled(!value.toBool()); });
            with(u"pex"_s, [&](const QVariant &value) { torrent->setPEXDisabled(!value.toBool()); });
            with(u"lsd"_s, [&](const QVariant &value) { torrent->setLSDDisabled(!value.toBool()); });
        }
    });
    return {};
}

QString QbtList::putCategory(const QString &name, const QVariantMap &wanted)
{
    if (!BitTorrent::Session::isValidCategoryName(name) || name.isEmpty())
        return tr("A category cannot be called so: %1").arg(name);
    if (const QString wrong = Adding::wrongFolder(wanted); !wrong.isEmpty())
        return wrong;
    auto *session = BitTorrent::Session::instance();
    const bool known = session->categories().contains(name);
    BitTorrent::CategoryOptions options;
    if (known)
        options = session->categoryOptions(name);
    options.savePath = Path(wanted.value(u"folder"_s).toString().trimmed());
    options.downloadPath.reset();
    if (wanted.contains(u"unfinished"_s))
        options.downloadPath = {wanted.value(u"unfinished"_s).toBool(), Path(wanted.value(u"unfinishedFolder"_s).toString().trimmed())};
    if (wanted.contains(u"limits"_s))
        options.shareLimits = limitsOf(wanted.value(u"limits"_s).toMap());
    known ? session->setCategoryOptions(name, options) : session->addCategory(name, options);
    showSoon();
    return {};
}

QVariantMap QbtList::categoryOptions(const QString &name) const
{
    const BitTorrent::CategoryOptions options = BitTorrent::Session::instance()->categoryOptions(name);
    QVariantMap result {{u"folder"_s, options.savePath.toString()}, {u"limits"_s, mapOf(options.shareLimits)}};
    if (options.downloadPath)
    {
        result.insert(u"unfinished"_s, options.downloadPath->enabled);
        result.insert(u"unfinishedFolder"_s, options.downloadPath->path.toString());
    }
    return result;
}

QString QbtList::renameFile(const int row, const QString &name)
{
    const QString path = files()->pathOf(row);
    BitTorrent::Torrent *torrent = current();
    if (!torrent || path.isEmpty())
        return {};
    const Path fresh {name.trimmed()};
    if (!fresh.isValid() || name.contains(u'/') || name.contains(u'\\'))
        return tr("A file cannot be called so: %1").arg(name);
    const Path before {path};
    const Path after = before.parentPath() / fresh;
    if (before == after)
        return {};
    try
    {
        files()->isFolder(row) ? torrent->renameFolder(before, after) : torrent->renameFile(before, after);
    }
    catch (const std::exception &error)
    {
        return QString::fromLocal8Bit(error.what());
    }
    catch (...)
    {
        return tr("Something is called so already: %1").arg(name);
    }
    return {};
}

QString QbtList::placeOf(const int id, const QString &path) const
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent || !torrent->hasMetadata())
        return {};
    // An unfinished file may have another name.
    const Path wanted {path};
    for (int file = 0; file < torrent->filesCount(); ++file)
    {
        if (torrent->filePath(file) == wanted)
            return (torrent->actualStorageLocation() / torrent->actualFilePath(file)).data();
    }
    return (torrent->actualStorageLocation() / wanted).data();
}

void QbtList::showSoon()
{
    if (!m_showing.isActive())
        m_showing.start();
}

void QbtList::note(const BitTorrent::Torrent *torrent)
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

void QbtList::forget(const BitTorrent::Torrent *torrent)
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

void QbtList::lookAtTrackers(const BitTorrent::Torrent *torrent, Torrent &result)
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

void QbtList::noteTrackers(const BitTorrent::Torrent *torrent)
{
    const auto place = m_places.constFind(torrent);
    if (place == m_places.cend())
        return;
    lookAtTrackers(torrent, m_all[*place]);
    showSoon();
}

Torrent QbtList::describe(const BitTorrent::Torrent *torrent, const Torrent &before) const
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

QList<BitTorrent::Torrent *> QbtList::selectedTorrents() const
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

void QbtList::startSelected()
{
    for (BitTorrent::Torrent *torrent : selectedTorrents())
        torrent->start();
}

void QbtList::stopSelected()
{
    for (BitTorrent::Torrent *torrent : selectedTorrents())
        torrent->stop();
}

void QbtList::removeSelected(const bool withFiles)
{
    const auto option = withFiles ? BitTorrent::TorrentRemoveOption::RemoveContent : BitTorrent::TorrentRemoveOption::KeepContent;
    for (const BitTorrent::Torrent *torrent : selectedTorrents())
        BitTorrent::Session::instance()->removeTorrent(torrent->id(), option);
}

const BitTorrent::Torrent *QbtList::find(const int id) const
{
    const auto found = std::ranges::find(m_all, id, &Torrent::id);
    return found == m_all.cend() ? nullptr : m_handles.at(found - m_all.cbegin());
}

QVariantMap QbtList::moreDetails(const int id) const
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

QList<TorrentFile> QbtList::filesOf(const int id) const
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

QList<TorrentFileState> QbtList::fileStatesOf(const int id) const
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent || !torrent->hasMetadata())
        return {};
    const QList<BitTorrent::DownloadPriority> priorities = torrent->filePriorities();
    const QList<qreal> progress = torrent->filesProgress();
    QList<TorrentFileState> states;
    states.reserve(priorities.size());
    for (qsizetype file = 0; file < priorities.size(); ++file)
        states.append({progress.value(file), Words::of(priorities.at(file))});
    return states;
}

void QbtList::setFilePriority(const int id, const QList<int> &files, const int priority)
{
    const BitTorrent::Torrent *known = find(id);
    BitTorrent::Torrent *torrent = known ? BitTorrent::Session::instance()->getTorrent(known->id()) : nullptr;
    if (!torrent || !torrent->hasMetadata() || !BitTorrent::isValidDownloadPriority(Words::priority(priority)))
        return;
    QList<BitTorrent::DownloadPriority> priorities = torrent->filePriorities();
    for (const int file : files)
    {
        if (file >= 0 && file < priorities.size())
            priorities[file] = Words::priority(priority);
    }
    torrent->prioritizeFiles(priorities);
    note(torrent);
}

void QbtList::changeSelected(const std::function<void (BitTorrent::Torrent *)> &change)
{
    for (BitTorrent::Torrent *torrent : selectedTorrents())
    {
        change(torrent);
        note(torrent);
    }
}

void QbtList::act(const TorrentList::Action action)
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

QVariantMap QbtList::optionsOfSelected() const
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

void QbtList::setOption(const QString &name, const bool on)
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

void QbtList::rename(const QString &name)
{
    const int row = selection()->currentRow();
    const BitTorrent::Torrent *known = row < 0 ? nullptr : find(torrents()->at(row).id);
    BitTorrent::Torrent *torrent = known ? BitTorrent::Session::instance()->getTorrent(known->id()) : nullptr;
    if (!torrent || name.trimmed().isEmpty())
        return;
    torrent->setName(name.trimmed());
    note(torrent);
}

void QbtList::moveTo(const QString &folder)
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

void QbtList::setCategory(const QString &name)
{
    changeSelected([&](BitTorrent::Torrent *torrent) { torrent->setCategory(name); });
}

void QbtList::setTag(const QString &name, const bool on)
{
    changeSelected([&](BitTorrent::Torrent *torrent) { on ? torrent->addTag(Tag(name)) : torrent->removeTag(Tag(name)); });
}

void QbtList::exportTo(const QString &folder)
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

void QbtList::removeCategory(const QString &name) { BitTorrent::Session::instance()->removeCategory(name); }

QString QbtList::addTag(const QString &name)
{
    const Tag tag {name.trimmed()};
    if (!tag.isValid())
        return tr("A tag cannot be called so: %1").arg(name);
    BitTorrent::Session::instance()->addTag(tag);
    return {};
}

void QbtList::removeTag(const QString &name) { BitTorrent::Session::instance()->removeTag(Tag(name)); }

QStringList QbtList::categoryNames() const { return BitTorrent::Session::instance()->categories(); }

QStringList QbtList::tagNames() const
{
    QStringList names;
    for (const Tag &tag : BitTorrent::Session::instance()->tags())
        names.append(tag.toString());
    return names;
}

QString QbtList::textOf(const int id, const QString &what) const
{
    const BitTorrent::Torrent *torrent = find(id);
    return !torrent ? QString() : what == u"magnet" ? torrent->createMagnetURI() : torrent->id().toString();
}

QString QbtList::contentOf(const int id) const
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent)
        return {};
    // A single file still on its way has another name or lies elsewhere.
    const Path content = torrent->contentPath();
    return (content.isEmpty() ? torrent->actualStorageLocation() / Path(u"."_s) : content).data();
}

BitTorrent::Torrent *QbtList::current() const
{
    const BitTorrent::Torrent *known = find(currentId());
    return known ? BitTorrent::Session::instance()->getTorrent(known->id()) : nullptr;
}

void QbtList::askFor(const int id, const QString &kind)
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

QVariantList QbtList::trackerLines(const BitTorrent::Torrent *torrent) const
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

QString QbtList::addLines(const QString &kind, const QString &text)
{
    if (const QString wrong = wrongAddress(kind, text); !wrong.isEmpty())
        return wrong;
    if (kind == u"trackers")
    {
        for (BitTorrent::Torrent *torrent : selectedTorrents())
            torrent->addTrackers(BitTorrent::parseTrackerEntries(text));
    }
    else if (kind == u"webSeeds")
    {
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

void QbtList::removeLines(const QString &kind, const QStringList &ids)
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

void QbtList::askTrackers(const QStringList &ids)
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

QString QbtList::trackersText() const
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

QString QbtList::setTrackersText(const QString &text)
{
    if (const QString wrong = wrongAddress(u"trackers"_s, text); !wrong.isEmpty())
        return wrong;
    if (BitTorrent::Torrent *torrent = current())
        torrent->replaceTrackers(BitTorrent::parseTrackerEntries(text));
    askFor(currentId(), u"trackers"_s);
    return {};
}
