// The parts of QbtEngine for new torrents and for what holds for single ones: options, limits, watched folders, making.

#include "qbtengine.h"

#include <QElapsedTimer>
#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>

#include "adder.h"
#include "base/bittorrent/addtorrentparams.h"
#include "base/bittorrent/categoryoptions.h"
#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/torrentcreator.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/net/downloadmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/torrentfileguard.h"
#include "base/torrentfileswatcher.h"
#include "base/utils/fs.h"
#include "maker.h"
#include "options.h"

using namespace Qt::Literals;
using BitTorrent::AddTorrentParams;
using BitTorrent::ShareLimits;
using BitTorrent::TorrentContentLayout;
using StopCondition = BitTorrent::Torrent::StopCondition;

namespace
{
    QVariantMap mapOf(const ShareLimits &limits)
    {
        return {{u"ratio"_s, limits.ratioLimit}, {u"time"_s, limits.seedingTimeLimit}, {u"idle"_s, limits.inactiveSeedingTimeLimit}, {u"mode"_s, int(limits.mode)}, {u"action"_s, int(limits.action)}};
    }

    ShareLimits limitsOf(const QVariantMap &map)
    {
        ShareLimits limits;
        limits.ratioLimit = map.value(u"ratio"_s, limits.ratioLimit).toDouble();
        limits.seedingTimeLimit = map.value(u"time"_s, limits.seedingTimeLimit).toInt();
        limits.inactiveSeedingTimeLimit = map.value(u"idle"_s, limits.inactiveSeedingTimeLimit).toInt();
        limits.mode = BitTorrent::ShareLimitsMode(map.value(u"mode"_s, int(limits.mode)).toInt());
        limits.action = BitTorrent::ShareLimitAction(map.value(u"action"_s, int(limits.action)).toInt());
        return limits;
    }
}

/** Missing entries mean: as usual. */
AddTorrentParams paramsOf(const QVariantMap &options)
{
    const auto maybe = [&](const QString &name) { return options.contains(name) ? std::optional(options.value(name).toBool()) : std::nullopt; };
    AddTorrentParams params;
    params.name = options.value(u"name"_s).toString().trimmed();
    params.category = options.value(u"category"_s).toString();
    for (const QString &tag : options.value(u"tags"_s).toStringList())
        params.tags.insert(Tag(tag));
    params.savePath = Path(options.value(u"folder"_s).toString().trimmed());
    params.useDownloadPath = maybe(u"unfinished"_s);
    params.downloadPath = Path(options.value(u"unfinishedFolder"_s).toString().trimmed());
    if (params.useDownloadPath == false)
        params.downloadPath = {};
    if (const auto start = maybe(u"start"_s))
        params.addStopped = !*start;
    params.addToQueueTop = maybe(u"top"_s);
    params.useAutoTMM = maybe(u"managed"_s);
    if (options.contains(u"stopAt"_s))
        params.stopCondition = StopCondition(options.value(u"stopAt"_s).toInt());
    if (options.contains(u"layout"_s))
        params.contentLayout = TorrentContentLayout(options.value(u"layout"_s).toInt());
    params.seedMode = options.value(u"trust"_s).toBool();
    params.sequential = options.value(u"sequential"_s).toBool();
    params.firstLastPiecePriority = options.value(u"firstLast"_s).toBool();
    params.addForced = options.value(u"forced"_s).toBool();
    const auto limit = [&](const QString &name) { return options.contains(name) ? options.value(name).toInt() * 1024 : -1; };
    params.downloadLimit = limit(u"downLimit"_s);
    params.uploadLimit = limit(u"upLimit"_s);
    params.shareLimits = limitsOf(options.value(u"limits"_s).toMap());
    return params;
}

QVariantMap optionsOf(const AddTorrentParams &params)
{
    QVariantMap options {{u"category"_s, params.category}, {u"trust"_s, params.seedMode}, {u"sequential"_s, params.sequential}, {u"firstLast"_s, params.firstLastPiecePriority}, {u"forced"_s, params.addForced}
        , {u"folder"_s, params.savePath.toString()}, {u"unfinishedFolder"_s, params.downloadPath.toString()}, {u"limits"_s, mapOf(params.shareLimits)}};
    QStringList tags;
    for (const Tag &tag : params.tags)
        tags.append(tag.toString());
    options.insert(u"tags"_s, tags);
    const auto put = [&](const QString &name, const std::optional<bool> &value) { if (value) options.insert(name, *value); };
    put(u"unfinished"_s, params.useDownloadPath);
    put(u"start"_s, params.addStopped ? std::optional(!*params.addStopped) : std::nullopt);
    put(u"top"_s, params.addToQueueTop);
    put(u"managed"_s, params.useAutoTMM);
    if (params.stopCondition)
        options.insert(u"stopAt"_s, int(*params.stopCondition));
    if (params.contentLayout)
        options.insert(u"layout"_s, int(*params.contentLayout));
    if (params.downloadLimit > 0)
        options.insert(u"downLimit"_s, params.downloadLimit / 1024);
    if (params.uploadLimit > 0)
        options.insert(u"upLimit"_s, params.uploadLimit / 1024);
    return options;
}

QString wrongFolder(const QVariantMap &options)
{
    for (const QString &name : {u"folder"_s, u"unfinishedFolder"_s})
    {
        const QString folder = options.value(name).toString().trimmed();
        if (!folder.isEmpty() && !QDir::isAbsolutePath(folder))
            return QbtEngine::tr("There is no such folder: %1").arg(folder);
    }
    return {};
}

/** What the window for adding shows just now. */
struct QbtEngine::Draft
{
    QString source;
    std::optional<BitTorrent::TorrentDescriptor> torrent;
    std::shared_ptr<TorrentFileGuard> guard;
    QList<int> priorities;
    bool asking = false; // the network for the files of a link
    QElapsedTimer asked;
};

QVariantMap QbtEngine::usualOptions() const
{
    const auto *session = BitTorrent::Session::instance();
    return {{u"folder"_s, session->savePath().toString()}, {u"unfinished"_s, session->isDownloadPathEnabled()}, {u"unfinishedFolder"_s, session->downloadPath().toString()}
        , {u"start"_s, !session->isAddTorrentStopped()}, {u"top"_s, session->isAddTorrentToQueueTop()}, {u"managed"_s, !session->isAutoTMMDisabledByDefault()}
        , {u"stopAt"_s, int(session->torrentStopCondition())}, {u"layout"_s, int(session->torrentContentLayout())}};
}

QVariantMap QbtEngine::foldersOf(const QString &category, const bool managed) const
{
    const auto *session = BitTorrent::Session::instance();
    const Path unfinished = session->suggestedDownloadPath(category, managed);
    return {{u"folder"_s, session->suggestedSavePath(category, managed).toString()}, {u"unfinished"_s, !unfinished.isEmpty()}, {u"unfinishedFolder"_s, unfinished.toString()}};
}

void QbtEngine::look(const QString &source)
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

void QbtEngine::tellDraft()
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
        m_adding->addKnown(source, torrent, {}, draft->guard);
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
                m_draft->priorities[i] = int(priorities.at(i));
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

void QbtEngine::tellDraftFiles()
{
    QList<TorrentFileState> states;
    for (const int priority : std::as_const(m_draft->priorities))
        states.append({0, priority});
    newFiles()->setStates(states);
}

void QbtEngine::setNewPriority(const QList<int> &files, const int priority)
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

void QbtEngine::metadataCame(const BitTorrent::TorrentInfo &info)
{
    if (!m_draft || !m_draft->asking || !info.matchesInfoHash(m_draft->torrent->infoHash()))
        return;
    m_draft->asking = false;
    m_draft->torrent->setTorrentInfo(info);
    tellDraft();
}

QString QbtEngine::addLooked(const QVariantMap &options)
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
            params.filePriorities.append(BitTorrent::DownloadPriority(priority));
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
            m_again.insert(draft->source, {10, [this, draft, params] { m_adding->addKnown(draft->source, *draft->torrent, params, draft->guard); }});
            tryAgain(draft->source);
        });
    }
    else
    {
        m_adding->addKnown(draft->source, *draft->torrent, params, draft->guard);
    }
    return {};
}

void QbtEngine::stopAsking(const std::shared_ptr<Draft> &draft, const std::function<void ()> &then)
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

bool QbtEngine::tryAgain(const QString &source)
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

void QbtEngine::dropLooked()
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

QVariantMap QbtEngine::limitsOfSelected() const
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

QString QbtEngine::setLimits(const QVariantMap &limits)
{
    if (const QString wrong = wrongFolder(limits); !wrong.isEmpty())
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

QString QbtEngine::putCategory(const QString &name, const QVariantMap &wanted)
{
    if (!BitTorrent::Session::isValidCategoryName(name) || name.isEmpty())
        return tr("A category cannot be called so: %1").arg(name);
    if (const QString wrong = wrongFolder(wanted); !wrong.isEmpty())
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

QVariantMap QbtEngine::categoryOptions(const QString &name) const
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

QString QbtEngine::renameFile(const int row, const QString &name)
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

QVariantList QbtEngine::watched() const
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

QString QbtEngine::watch(const QString &path, const QVariantMap &options)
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

void QbtEngine::unwatch(const QString &path) { TorrentFilesWatcher::instance()->removeWatchedFolder(Path(path)); }

int QbtEngine::piecesOf(const QVariantMap &job) const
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

void QbtEngine::make(const QVariantMap &job)
{
    stopMaking();
    makeOnce(job, 3);
}

void QbtEngine::makeOnce(const QVariantMap &job, const int tries)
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

void QbtEngine::stopMaking()
{
    if (QProcess *maker = std::exchange(m_maker, nullptr))
    {
        maker->kill();
        maker->waitForFinished(2000);
    }
}

QString QbtEngine::placeOf(const int id, const QString &path) const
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

void QbtEngine::mergeTrackers()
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

void QbtEngine::addInside(const int id)
{
    const BitTorrent::Torrent *torrent = find(id);
    if (!torrent)
        return;
    for (const Path &file : torrent->filePaths())
    {
        if (!file.hasExtension(u".torrent"_s))
            continue;
        AddTorrentParams params;
        params.savePath = torrent->savePath();
        m_adding->addTorrent((torrent->savePath() / file).data(), params);
    }
}
