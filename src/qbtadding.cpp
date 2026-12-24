#include "qbtadding.h"

#include <utility>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTimer>
#include <QUrl>

#include "adder.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/torrentcreator.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/net/downloadmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/torrentfileguard.h"
#include "base/torrentfileswatcher.h"
#include "host.h"
#include "maker.h"
#include "options.h"
#include "qbtlist.h"

using namespace Qt::Literals;
using BitTorrent::AddTorrentParams;
using BitTorrent::TorrentContentLayout;
using StopCondition = BitTorrent::Torrent::StopCondition;

/** What the window for adding shows just now. */
struct QbtAdding::Draft
{
    QString source;
    std::optional<BitTorrent::TorrentDescriptor> torrent;
    std::shared_ptr<TorrentFileGuard> guard;
    QList<int> priorities;
    bool asking = false; // the network for the files of a link
    QElapsedTimer asked;
};

void QbtAdding::begin(Host *host)
{
    m_adder = new Adder(host, BitTorrent::Session::instance(), this);
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::metadataDownloaded, this, &QbtAdding::metadataCame);
    connect(m_adder, &AddTorrentManager::torrentAdded, this, [this](const QString &source) { m_again.remove(source); });
    connect(m_adder, &AddTorrentManager::addTorrentFailed, this, [this](const QString &source, const QString &reason)
    {
        if (!tryAgain(source))
            emit failed(tr("Could not add %1: %2").arg(source, reason));
    });
    connect(m_adder, &AddTorrentManager::duplicateTorrentDetected, this, [this](const QString &, const BitTorrent::Torrent *torrent, const QString &)
    {
        if (!m_second)
            emit failed(tr("%1 is already in the list").arg(torrent->name()));
    });
    TorrentFilesWatcher::initInstance();
    host->begin(m_adder);
    connect(host, &Host::moreInside, this, [this](const BitTorrent::Torrent *torrent)
    {
        const PathList files = torrent->filePaths();
        emit moreInside(m_list->idOf(torrent), torrent->name(), int(std::ranges::count_if(files, [](const Path &file) { return file.hasExtension(u".torrent"_s); })));
    });
}

void QbtAdding::end()
{
    BitTorrent::Session::instance()->disconnect(this);
    TorrentFilesWatcher::freeInstance();
    delete std::exchange(m_adder, nullptr);
}

QVariantMap QbtAdding::usualOptions() const
{
    const auto *session = BitTorrent::Session::instance();
    return {{u"folder"_s, session->savePath().toString()}, {u"unfinished"_s, session->isDownloadPathEnabled()}, {u"unfinishedFolder"_s, session->downloadPath().toString()}
        , {u"start"_s, !session->isAddTorrentStopped()}, {u"top"_s, session->isAddTorrentToQueueTop()}, {u"managed"_s, !session->isAutoTMMDisabledByDefault()}
        , {u"stopAt"_s, Words::of(session->torrentStopCondition())}, {u"layout"_s, Words::of(session->torrentContentLayout())}};
}

QVariantMap QbtAdding::foldersOf(const QString &category, const bool managed) const
{
    const auto *session = BitTorrent::Session::instance();
    const Path unfinished = session->suggestedDownloadPath(category, managed);
    return {{u"folder"_s, session->suggestedSavePath(category, managed).toString()}, {u"unfinished"_s, !unfinished.isEmpty()}, {u"unfinishedFolder"_s, unfinished.toString()}};
}

void QbtAdding::look(const QString &source)
{
    dropLooked();
    m_draft = std::make_shared<Draft>();
    m_draft->source = source;
    const auto fail = [this, source](const QString &why)
    {
        m_draft.reset();
        emit looked({{u"source"_s, source}, {u"problem"_s, tr("Could not add %1: %2").arg(source, why)}});
    };

    if (Net::DownloadManager::hasSupportedScheme(source))
    {
        emit looked({{u"source"_s, source}, {u"name"_s, source}, {u"waiting"_s, tr("Getting the torrent file…")}});
        const auto *preferences = Preferences::instance();
        Net::DownloadManager::instance()->download(Net::DownloadRequest(source).limit(preferences->getTorrentFileSizeLimit()), preferences->useProxyForGeneralPurposes(), this
            , [this, source, fail](const Net::DownloadResult &result)
        {
            if (!m_draft || m_draft->source != source)
                return;
            const bool link = result.status == Net::DownloadStatus::RedirectedToMagnet;
            if (!link && result.status != Net::DownloadStatus::Success)
                return fail(result.errorString);
            const auto torrent = link ? BitTorrent::TorrentDescriptor::parse(result.magnetURI) : BitTorrent::TorrentDescriptor::load(result.data);
            if (!torrent)
                return fail(torrent.error());
            m_draft->torrent = *torrent;
            tellDraft();
        });
        return;
    }
    if (const auto link = BitTorrent::TorrentDescriptor::parse(source))
    {
        m_draft->torrent = *link;
    }
    else if (source.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        return fail(link.error());
    }
    else
    {
        const Path path {source.startsWith(u"file://", Qt::CaseInsensitive) ? QUrl::fromEncoded(source.toLocal8Bit()).toLocalFile() : source};
        m_draft->guard = std::make_shared<TorrentFileGuard>(path);
        const auto torrent = BitTorrent::TorrentDescriptor::loadFromFile(path);
        if (!torrent)
        {
            m_draft->guard->setAutoRemove(false);
            return fail(torrent.error());
        }
        m_draft->torrent = *torrent;
    }
    tellDraft();
}

void QbtAdding::tellDraft()
{
    const BitTorrent::TorrentDescriptor &torrent = *m_draft->torrent;
    auto *session = BitTorrent::Session::instance();
    if (BitTorrent::Torrent *known = session->findTorrent(torrent.infoHash()))
    {
        // The other way knows what to do with trackers of a second source.
        const QString source = m_draft->source;
        const auto draft = std::exchange(m_draft, nullptr);
        const bool asks = !session->isMergeTrackersEnabled() && !known->isPrivate() && !(torrent.info() && torrent.info()->isPrivate()) && !(torrent.trackers().isEmpty() && torrent.urlSeeds().isEmpty());
        m_second = asks ? draft : nullptr;
        m_adder->addKnown(source, torrent, {}, draft->guard);
        emit looked({{u"source"_s, source}, {u"problem"_s, QString()}});
        if (asks)
            emit alreadyHere(known->name());
        return;
    }
    QVariantMap about {{u"source"_s, m_draft->source}, {u"name"_s, torrent.name()}, {u"hash"_s, torrent.infoHash().toTorrentID().toString()}, {u"comment"_s, torrent.comment()}, {u"creator"_s, torrent.creator()}
        , {u"date"_s, TorrentModel::date(torrent.creationDate().isValid() ? torrent.creationDate().toSecsSinceEpoch() : 0)}, {u"known"_s, torrent.info().has_value()}};
    if (torrent.info())
    {
        const BitTorrent::TorrentInfo &info = *torrent.info();
        about.insert(u"size"_s, TorrentModel::bytes(info.totalSize()));
        about.insert(u"private"_s, info.isPrivate());
        QList<TorrentFile> files;
        for (int file = 0; file < info.filesCount(); ++file)
            files.append({info.filePath(file).data(), info.fileSize(file)});
        QStringList names;
        for (const TorrentFile &file : std::as_const(files))
            names.append(file.path);
        m_draft->priorities = QList<int>(files.size(), FileModel::Normal);
        if (session->isExcludedFileNamesEnabled())
        {
            QList<BitTorrent::DownloadPriority> priorities;
            session->applyFilenameFilter(info.filePaths(), priorities);
            for (qsizetype i = 0; i < priorities.size(); ++i)
                m_draft->priorities[i] = Words::of(priorities.at(i));
        }
        newFiles()->setFiles(files);
        tellDraftFiles();
    }
    else if (!m_draft->asking)
    {
        about.insert(u"waiting"_s, tr("Asking other peers for the files…"));
        // It is refused only when somebody asks for the same files already.
        session->downloadMetadata(torrent);
        m_draft->asking = true;
        m_draft->asked.start();
    }
    emit looked(about);
}

void QbtAdding::tellDraftFiles()
{
    QList<TorrentFileState> states;
    for (const int priority : std::as_const(m_draft->priorities))
        states.append({0, priority});
    newFiles()->setStates(states);
}

void QbtAdding::setNewPriority(const QList<int> &files, const int priority)
{
    if (!m_draft)
        return;
    for (const int file : files)
    {
        if (file >= 0 && file < m_draft->priorities.size())
            m_draft->priorities[file] = priority;
    }
    tellDraftFiles();
}

void QbtAdding::metadataCame(const BitTorrent::TorrentInfo &info)
{
    if (!m_draft || !m_draft->asking || !info.matchesInfoHash(m_draft->torrent->infoHash()))
        return;
    m_draft->asking = false;
    m_draft->torrent->setTorrentInfo(info);
    tellDraft();
}

QString QbtAdding::addLooked(const QVariantMap &options)
{
    if (!m_draft || !m_draft->torrent)
        return tr("Nothing is known of this torrent yet");
    if (const QString wrong = wrongFolder(options); !wrong.isEmpty())
        return wrong;
    AddTorrentParams params = paramsOf(options);
    if (params.useAutoTMM.value_or(false))
    {
        params.savePath = {};
        params.downloadPath = {};
        params.useDownloadPath = std::nullopt;
    }
    if (m_draft->torrent->info())
    {
        for (const int priority : std::as_const(m_draft->priorities))
            params.filePriorities.append(Words::priority(priority));
        if (std::ranges::all_of(m_draft->priorities, [](const int priority) { return priority == FileModel::Skip; }))
            return tr("No file is chosen");
    }
    const auto draft = std::exchange(m_draft, nullptr);
    newFiles()->setFiles({});
    if (draft->asking)
    {
        // What asked for the files is a torrent of its own inside the engine; until it is gone, this one counts as known.
        stopAsking(draft, [this, draft, params]
        {
            m_again.insert(draft->source, {10, [this, draft, params] { m_adder->addKnown(draft->source, *draft->torrent, params, draft->guard); }});
            tryAgain(draft->source);
        });
    }
    else
    {
        m_adder->addKnown(draft->source, *draft->torrent, params, draft->guard);
    }
    return {};
}

void QbtAdding::stopAsking(const std::shared_ptr<Draft> &draft, const std::function<void ()> &then)
{
    // The session can take back only what libtorrent has begun already; before that it would run on unseen.
    const auto wait = std::max<qint64>(0, 1000 - draft->asked.elapsed());
    QTimer::singleShot(wait, this, [this, draft, then]
    {
        const BitTorrent::InfoHash hash = draft->torrent->infoHash();
        if (!m_draft || !m_draft->torrent || m_draft->torrent->infoHash() != hash)
            BitTorrent::Session::instance()->cancelDownloadMetadata(hash.toTorrentID());
        if (then)
            then();
    });
}

bool QbtAdding::tryAgain(const QString &source)
{
    const auto again = m_again.find(source);
    if (again == m_again.end())
        return false;
    if (--again->first <= 0)
    {
        m_again.erase(again);
        return false;
    }
    QTimer::singleShot(300, this, [this, source] { if (const auto add = m_again.value(source).second) add(); });
    return true;
}

void QbtAdding::dropLooked()
{
    if (!m_draft)
        return;
    const auto draft = std::exchange(m_draft, nullptr);
    if (draft->asking)
        stopAsking(draft);
    if (draft->guard)
        draft->guard->setAutoRemove(false);
    newFiles()->setFiles({});
}

QVariantList QbtAdding::watched() const
{
    QVariantList result;
    if (const auto *watcher = TorrentFilesWatcher::instance())
    {
        const auto folders = watcher->folders();
        for (auto folder = folders.cbegin(); folder != folders.cend(); ++folder)
        {
            QVariantMap options = optionsOf(folder->addTorrentParams);
            options.insert(u"recursive"_s, folder->recursive);
            result.append(QVariantMap {{u"path"_s, folder.key().toString()}, {u"options"_s, options}});
        }
    }
    std::ranges::sort(result, {}, [](const QVariant &one) { return one.toMap().value(u"path"_s).toString(); });
    return result;
}

QString QbtAdding::watch(const QString &path, const QVariantMap &options)
{
    if (!QFileInfo(path).isDir())
        return tr("There is no such folder: %1").arg(path);
    if (const QString wrong = wrongFolder(options); !wrong.isEmpty())
        return wrong;
    try
    {
        TorrentFilesWatcher::instance()->setWatchedFolder(Path(path), {paramsOf(options), options.value(u"recursive"_s).toBool()});
    }
    catch (...)
    {
        return tr("This folder cannot be watched: %1").arg(path);
    }
    return {};
}

void QbtAdding::unwatch(const QString &path) { TorrentFilesWatcher::instance()->removeWatchedFolder(Path(path)); }

int QbtAdding::piecesOf(const QVariantMap &job) const
{
    try
    {
        return BitTorrent::TorrentCreator::calculateTotalPieces(Path(job.value(u"path"_s).toString()), job.value(u"pieceSize"_s).toInt(), !job.value(u"dotfiles"_s).toBool(), BitTorrent::TorrentFormat(job.value(u"format"_s, 2).toInt()));
    }
    catch (...)
    {
        return 0;
    }
}

void QbtAdding::make(const QVariantMap &job)
{
    stopMaking();
    makeOnce(job, 3);
}

void QbtAdding::makeOnce(const QVariantMap &job, const int tries)
{
    m_maker = new QProcess(this);
    m_maker->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    const auto told = std::make_shared<bool>(false);
    connect(m_maker, &QProcess::readyReadStandardOutput, this, [this, job, told, maker = m_maker]
    {
        while (maker == m_maker && maker->canReadLine())
        {
            const QList<QByteArray> words = maker->readLine().trimmed().split(' ');
            const auto text = [&](const qsizetype word) { return QString::fromUtf8(QByteArray::fromBase64(words.value(word))); };
            if (words.first() == "progress")
            {
                emit making(words.value(1).toInt());
            }
            else if (words.first() == "failed")
            {
                *told = true;
                emit made({}, text(1));
            }
            else if (words.first() == "done")
            {
                *told = true;
                if (job.value(u"seed"_s).toBool())
                {
                    AddTorrentParams params;
                    params.addStopped = false;
                    params.contentLayout = TorrentContentLayout::Original;
                    params.savePath = Path(text(2));
                    params.seedMode = true;
                    params.stopCondition = StopCondition::None;
                    params.useAutoTMM = false; // or the usual folder would be taken
                    params.useDownloadPath = false;
                    if (job.value(u"forever"_s).toBool())
                        params.shareLimits = {.ratioLimit = BitTorrent::NO_RATIO_LIMIT, .seedingTimeLimit = BitTorrent::NO_SEEDING_TIME_LIMIT, .inactiveSeedingTimeLimit = BitTorrent::NO_SEEDING_TIME_LIMIT};
                    if (const auto torrent = BitTorrent::TorrentDescriptor::loadFromFile(Path(text(1))))
                        BitTorrent::Session::instance()->addTorrent(*torrent, params);
                }
                emit made(QDir::toNativeSeparators(text(1)), {});
            }
        }
    });
    const auto end = [this, job, tries, told, maker = m_maker]
    {
        maker->deleteLater();
        if (maker != m_maker)
            return;
        m_maker = nullptr;
        if (*told)
            return;
        // It may crash on Windows before it could tell.
        if (tries > 1)
            makeOnce(job, tries - 1);
        else
            emit made({}, tr("The torrent could not be made"));
    };
    connect(m_maker, &QProcess::finished, this, end);
    connect(m_maker, &QProcess::errorOccurred, this, [end](const QProcess::ProcessError error) { if (error == QProcess::FailedToStart) end(); });
    m_maker->start(QCoreApplication::applicationFilePath(), {Maker::option, QString::fromLatin1(QJsonDocument(QJsonObject::fromVariantMap(job)).toJson(QJsonDocument::Compact).toBase64())});
}

void QbtAdding::stopMaking()
{
    if (QProcess *maker = std::exchange(m_maker, nullptr))
    {
        maker->kill();
        maker->waitForFinished(2000);
    }
}

void QbtAdding::mergeTrackers()
{
    const auto second = std::exchange(m_second, nullptr);
    if (!second)
        return;
    if (BitTorrent::Torrent *known = BitTorrent::Session::instance()->findTorrent(second->torrent->infoHash()); known && !known->isPrivate())
    {
        known->addTrackers(second->torrent->trackers());
        known->addUrlSeeds(second->torrent->urlSeeds());
    }
}

void QbtAdding::addInside(const int id)
{
    const BitTorrent::Torrent *torrent = m_list->find(id);
    if (!torrent)
        return;
    for (const Path &file : torrent->filePaths())
    {
        if (!file.hasExtension(u".torrent"_s))
            continue;
        AddTorrentParams params;
        params.savePath = torrent->savePath();
        m_adder->addTorrent((torrent->savePath() / file).data(), params);
    }
}

void QbtAdding::add(const QString &source, const QVariantMap &options)
{
    if (const QString trimmed = source.trimmed(); m_adder && !trimmed.isEmpty())
        m_adder->addTorrent(trimmed, paramsOf(options));
}
