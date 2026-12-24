#include "demolist.h"

#include <algorithm>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include "adding.h"

using namespace Qt::Literals;
using State = Torrent::State;

DemoList::DemoList(const int count)
{
    m_all.reserve(count);
    for (int i = 0; i < count; ++i)
        m_all.append(invent());
    show(m_all);
}

Torrent DemoList::invent()
{
    static const QStringList names {u"ubuntu-%1.04-desktop-amd64.iso"_s, u"debian-13.%1.0-amd64-netinst.iso"_s, u"Fedora-Workstation-Live-%1.x86_64.iso"_s
        , u"archlinux-2026.%1.01-x86_64.iso"_s, u"linuxmint-22.%1-cinnamon-64bit.iso"_s, u"LibreOffice_26.%1_Win_x86-64.msi"_s, u"Big Buck Bunny 4K, part %1"_s
        , u"Sintel, open movie, version %1"_s, u"Wikipedia dump, volume %1"_s, u"openSUSE-Leap-16.%1-DVD-x86_64.iso"_s, u"Project Gutenberg collection %1"_s
        , u"blender-5.%1-linux-x64.tar.xz"_s};
    static const QStringList categories {{}, u"Linux"_s, u"Films"_s, u"Books"_s, u"Programs"_s};
    static constexpr State states[] {State::Seeding, State::Seeding, State::Seeding, State::Completed, State::Completed, State::Stopped
        , State::Stopped, State::Stopped, State::Queued, State::Queued, State::Stalled, State::Checking, State::Error, State::Downloading};

    Torrent torrent;
    torrent.id = m_nextId++;
    torrent.name = names.at(m_random.bounded(int(names.size()))).arg(m_random.bounded(1, 40));
    torrent.category = categories.at(m_random.bounded(int(categories.size())));
    torrent.state = states[m_random.bounded(int(std::size(states)))];
    torrent.size = m_random.bounded(qint64(3) << 20, qint64(60) << 30);
    const bool done = torrent.state == State::Seeding || torrent.state == State::Completed;
    torrent.progress = done ? 1 : m_random.bounded(0.99);
    torrent.seeds = torrent.state == State::Stopped ? 0 : m_random.bounded(400);
    torrent.peers = torrent.state == State::Stopped ? 0 : m_random.bounded(90);
    if (torrent.state == State::Downloading)
        torrent.down = m_random.bounded(20'000, 900'000);
    if (torrent.state == State::Seeding || torrent.state == State::Downloading)
        torrent.up = m_random.bounded(3) ? m_random.bounded(1'000, 60'000) : 0;
    if (torrent.id % 7 == 0)
        torrent.tags.append(u"keep"_s);
    torrent.ratio = m_random.bounded(4.0);
    torrent.added = QDateTime(QDate(2026, 12, 23), QTime(15, 0)).toSecsSinceEpoch() - m_random.bounded(200 * 86400);
    torrent.seedsAll = torrent.seeds * 3 + torrent.id % 5;
    torrent.peersAll = torrent.peers * 2;
    torrent.queue = torrent.state == State::Queued ? torrent.id : 0;
    torrent.popularity = torrent.ratio * 2;
    torrent.created = torrent.added - 86400 * (1 + torrent.id % 90);
    torrent.finished = done ? torrent.added + 3600 : 0;
    if (torrent.id % 9)
        torrent.trackers = torrent.id % 2 ? QStringList {u"tracker.example.org"_s} : QStringList {u"open.example.net"_s, u"tracker.example.org"_s};
    torrent.tracker = torrent.trackers.isEmpty() ? QString() : u"udp://%1:1337/announce"_s.arg(torrent.trackers.first());
    torrent.trackerTrouble = torrent.trackers.isEmpty() ? 0 : torrent.id % 20 == 1 ? Torrent::TrackerError : torrent.id % 20 == 2 ? Torrent::TrackerUnreachable : 0;
    torrent.upLimit = torrent.id % 6 ? 0 : 512 * 1024;
    torrent.have = torrent.downloaded = qint64(double(torrent.size) * torrent.progress);
    torrent.uploaded = qint64(double(torrent.downloaded) * torrent.ratio);
    torrent.sessionDown = torrent.downloaded / 7;
    torrent.sessionUp = torrent.uploaded / 9;
    torrent.remaining = torrent.size - torrent.have;
    torrent.timeActive = 3600 * (1 + torrent.id % 300);
    torrent.folder = u"/home/me/Torrents"_s;
    torrent.ratioLimit = torrent.id % 4 ? -1 : 2;
    torrent.seenComplete = torrent.added + 7200;
    torrent.sinceActivity = torrent.down > 0 || torrent.up > 0 ? 0 : torrent.id * 97;
    torrent.totalSize = torrent.size;
    torrent.availability = done ? -1 : torrent.seeds / 10.0;
    torrent.hashV1 = QString::fromLatin1(QCryptographicHash::hash(QByteArray::number(torrent.id), QCryptographicHash::Sha1).toHex());
    torrent.reannounce = torrent.trackers.isEmpty() ? 0 : 60 * (1 + torrent.id % 30);
    torrent.isPrivate = torrent.id % 11 == 0;
    return torrent;
}

std::pair<float, float> DemoList::tick()
{
    float down = 0;
    float up = 0;
    for (Torrent &torrent : m_all)
    {
        if (torrent.state == State::Downloading)
        {
            torrent.progress = std::min(1.0, torrent.progress + double(torrent.down) / double(torrent.size));
            torrent.down = std::max<qint64>(5'000, torrent.down + m_random.bounded(-50'000, 50'000));
            if (torrent.progress >= 1)
            {
                torrent.state = State::Seeding;
                torrent.down = 0;
                emit finished(torrent.name);
            }
        }
        if (torrent.up > 0)
            torrent.up = std::max<qint64>(1'000, torrent.up + m_random.bounded(-50'000, 50'000));
        down += float(torrent.down);
        up += float(torrent.up);
    }
    show(m_all);
    return {down, up};
}

bool DemoList::has(const QString &source) const { return find(m_sources.value(source)); }

void DemoList::put(const QString &source, const QVariantMap &options)
{
    Torrent torrent = invent();
    if (!options.value(u"start"_s, true).toBool())
    {
        torrent.state = State::Stopped;
        torrent.progress = 0;
        torrent.down = torrent.up = 0;
        torrent.seeds = torrent.peers = 0;
    }
    const QString name = options.value(u"name"_s).toString().trimmed();
    torrent.name = name.isEmpty() ? source : name;
    torrent.added = QDateTime::currentSecsSinceEpoch();
    torrent.category = options.value(u"category"_s).toString();
    torrent.tags = options.value(u"tags"_s).toStringList();
    torrent.downLimit = options.value(u"downLimit"_s).toInt() * 1024;
    torrent.upLimit = options.value(u"upLimit"_s).toInt() * 1024;
    torrent.isPrivate = false;
    if (const QString folder = options.value(u"folder"_s).toString().trimmed(); !folder.isEmpty())
        torrent.folder = folder;
    for (const QString &tag : std::as_const(torrent.tags))
        addTag(tag);
    for (const QString &option : {u"sequential"_s, u"firstLast"_s, u"managed"_s})
    {
        if (options.value(option).toBool())
            m_options[option].insert(torrent.id);
    }
    if (const QVariantMap limits = options.value(u"limits"_s).toMap(); !limits.isEmpty())
        m_limits[torrent.id].insert(u"limits"_s, limits);
    m_sources.insert(source, torrent.id);
    m_all.append(torrent);
    show(m_all);
    emit added(torrent.name);
}

const Torrent *DemoList::find(const int id) const
{
    const auto found = std::ranges::find(m_all, id, &Torrent::id);
    return found == m_all.cend() ? nullptr : &*found;
}

void DemoList::changeSelected(const std::function<void (Torrent &)> &change)
{
    const QList<int> selected = selectedIds();
    const QSet<int> ids {selected.cbegin(), selected.cend()};
    for (Torrent &torrent : m_all)
    {
        if (ids.contains(torrent.id))
            change(torrent);
    }
    show(m_all);
}

void DemoList::startSelected()
{
    changeSelected([](Torrent &torrent)
    {
        if (torrent.state != State::Stopped)
            return;
        torrent.state = torrent.progress >= 1 ? State::Seeding : State::Downloading;
        torrent.down = torrent.progress >= 1 ? 0 : 1'000'000;
    });
}

void DemoList::stopSelected()
{
    changeSelected([](Torrent &torrent)
    {
        torrent.state = State::Stopped;
        torrent.down = torrent.up = torrent.seeds = torrent.peers = 0;
    });
}

void DemoList::removeSelected(bool)
{
    const QList<int> selected = selectedIds();
    const QSet<int> ids {selected.cbegin(), selected.cend()};
    m_all.removeIf([&](const Torrent &torrent) { return ids.contains(torrent.id); });
    show(m_all);
}

QList<TorrentFile> DemoList::filesOf(const int id) const
{
    const Torrent *torrent = find(id);
    if (!torrent)
        return {};
    QList<TorrentFile> files;
    if (id % 3)
    {
        files.append({torrent->name, torrent->size});
    }
    else
    {
        for (int part = 1; part <= 12; ++part)
            files.append({u"%1/Part %2/%3.bin"_s.arg(torrent->name).arg((part - 1) / 4 + 1).arg(part), torrent->size / 13});
        files.append({torrent->name + u"/Read me.txt"_s, torrent->size - torrent->size / 13 * 12});
    }
    for (const auto &[file, path] : m_paths.value(id).asKeyValueRange())
        files[file].path = path;
    return files;
}

QList<TorrentFileState> DemoList::fileStatesOf(const int id) const
{
    const Torrent *torrent = find(id);
    if (!torrent)
        return {};
    const QHash<int, int> priorities = m_priorities.value(id);
    QList<TorrentFileState> states;
    const int count = id % 3 ? 1 : 13;
    // The first ones are done first.
    for (int file = 0; file < count; ++file)
        states.append({std::clamp(torrent->progress * count - file, 0.0, 1.0), priorities.value(file, FileModel::Normal)});
    return states;
}

void DemoList::setFilePriority(const int id, const QList<int> &files, const int priority)
{
    for (const int file : files)
        m_priorities[id][file] = priority;
}

void DemoList::act(const TorrentList::Action action)
{
    if (action == ForceStart)
        startSelected();
    if (action == Recheck)
        changeSelected([](Torrent &torrent) { torrent.state = State::Checking; });
}

QVariantMap DemoList::optionsOfSelected() const
{
    const QList<int> ids = selectedIds();
    const auto some = [&](const auto &has)
    {
        const auto count = std::ranges::count_if(ids, has);
        return count == 0 ? 0 : count == ids.size() ? 2 : 1;
    };
    QVariantMap result {{u"metadata"_s, true}, {u"queueing"_s, m_queueing}};
    for (const QString &name : {u"sequential"_s, u"firstLast"_s, u"superSeeding"_s, u"managed"_s})
        result.insert(name, some([&](const int id) { return m_options.value(name).contains(id); }));
    QList<Torrent> chosen;
    std::ranges::copy_if(m_all, std::back_inserter(chosen), [&](const Torrent &torrent) { return ids.contains(torrent.id); });
    QVariantMap tags;
    for (const QString &tag : m_tags)
    {
        const auto count = std::ranges::count_if(chosen, [&](const Torrent &torrent) { return torrent.tags.contains(tag); });
        tags.insert(tag, count == 0 ? 0 : count == chosen.size() ? 2 : 1);
    }
    result.insert(u"tags"_s, tags);
    if (!chosen.isEmpty() && std::ranges::all_of(chosen, [&](const Torrent &torrent) { return torrent.category == chosen.first().category; }))
        result.insert(u"category"_s, chosen.first().category);
    return result;
}

void DemoList::setOption(const QString &name, const bool on)
{
    for (const int id : selectedIds())
        on ? void(m_options[name].insert(id)) : void(m_options[name].remove(id));
}

namespace
{
    /** All of them, as the real engine tells them too. */
    QVariantMap whole(const QVariantMap &limits)
    {
        QVariantMap all {{u"ratio"_s, -2.0}, {u"time"_s, -2.0}, {u"idle"_s, -2.0}, {u"mode"_s, u"usual"_s}, {u"action"_s, u"usual"_s}};
        all.insert(limits);
        return all;
    }
}

QVariantMap DemoList::limitsOfSelected() const
{
    const QList<int> ids = selectedIds();
    if (ids.isEmpty())
        return {};
    const auto of = [&](const int id)
    {
        const Torrent &torrent = *find(id);
        const QVariantMap own = m_limits.value(id);
        return QVariantMap {{u"folder"_s, torrent.folder}, {u"unfinishedFolder"_s, torrent.unfinishedFolder}, {u"managed"_s, isManaged(id)}, {u"downLimit"_s, int(torrent.downLimit / 1024)}, {u"upLimit"_s, int(torrent.upLimit / 1024)}
            , {u"limits"_s, whole(own.value(u"limits"_s).toMap())}, {u"dht"_s, own.value(u"dht"_s, true)}, {u"pex"_s, own.value(u"pex"_s, true)}, {u"lsd"_s, own.value(u"lsd"_s, true)}
            , {u"comment"_s, moreDetails(id).value(u"comment"_s)}};
    };
    // A key that is missing means: they differ.
    QVariantMap result = of(ids.first());
    for (const int id : ids)
    {
        const QVariantMap other = of(id);
        result.removeIf([&](const auto &one) { return other.value(one.key()) != one.value(); });
    }
    result.insert(u"private"_s, std::ranges::all_of(ids, [&](const int id) { return find(id)->isPrivate; }));
    return result;
}

QString DemoList::setLimits(const QVariantMap &limits)
{
    if (const QString wrong = Adding::wrongFolder(limits); !wrong.isEmpty())
        return wrong;
    if (limits.contains(u"managed"_s))
        setOption(u"managed"_s, limits.value(u"managed"_s).toBool());
    changeSelected([&](Torrent &torrent)
    {
        if (!isManaged(torrent.id))
        {
            if (const QString folder = limits.value(u"folder"_s).toString().trimmed(); !folder.isEmpty())
                torrent.folder = folder;
            torrent.unfinishedFolder = limits.value(u"unfinishedFolder"_s, torrent.unfinishedFolder).toString().trimmed();
        }
        torrent.downLimit = limits.value(u"downLimit"_s, torrent.downLimit / 1024).toLongLong() * 1024;
        torrent.upLimit = limits.value(u"upLimit"_s, torrent.upLimit / 1024).toLongLong() * 1024;
        for (const QString &name : {u"limits"_s, u"comment"_s, u"dht"_s, u"pex"_s, u"lsd"_s})
        {
            if (limits.contains(name) && !(torrent.isPrivate && name.size() == 3))
                m_limits[torrent.id].insert(name, limits.value(name));
        }
    });
    return {};
}

void DemoList::rename(const QString &name)
{
    const auto torrent = std::ranges::find(m_all, currentId(), &Torrent::id);
    if (torrent == m_all.end() || name.trimmed().isEmpty())
        return;
    torrent->name = name.trimmed();
    show(m_all);
}

QString DemoList::renameFile(const int row, const QString &name)
{
    const QString path = files()->pathOf(row);
    if (path.isEmpty())
        return {};
    const QString fresh = name.trimmed();
    if (fresh.isEmpty() || fresh.contains(u'/') || fresh.contains(u'\\'))
        return tr("A file cannot be called so: %1").arg(name);
    const int id = currentId();
    const QString after = path.first(path.lastIndexOf(u'/') + 1) + fresh;
    const QList<TorrentFile> all = filesOf(id);
    if (after != path && std::ranges::any_of(all, [&](const TorrentFile &one) { return one.path == after || one.path.startsWith(after + u'/'); }))
        return tr("Something is called so already: %1").arg(name);
    for (int file = 0; file < all.size(); ++file)
    {
        const QString &one = all.at(file).path;
        if (one == path || one.startsWith(path + u'/'))
            m_paths[id].insert(file, after + one.sliced(path.size()));
    }
    readFilesAgain();
    return {};
}

void DemoList::moveTo(const QString &folder)
{
    if (!QFileInfo(folder).isDir())
    {
        emit failed(tr("There is no such folder: %1").arg(folder));
        return;
    }
    setOption(u"managed"_s, false);
    changeSelected([&](Torrent &torrent) { torrent.folder = folder; });
}

void DemoList::exportTo(const QString &) { emit failed(tr("Nothing is written here, as all torrents are made up")); }

void DemoList::setCategory(const QString &name)
{
    if (name.isEmpty() || m_categories.contains(name))
        changeSelected([&](Torrent &torrent) { torrent.category = name; });
}

void DemoList::setTag(const QString &name, const bool on)
{
    if (on && !addTag(name).isEmpty())
        return;
    changeSelected([&](Torrent &torrent)
    {
        torrent.tags.removeAll(name);
        if (on)
            torrent.tags.append(name);
    });
}

QString DemoList::putCategory(const QString &name, const QVariantMap &options)
{
    // The rule of the real engine: slashes only between names, and no other ones.
    static const QRegularExpression sound {uR"(^[^\\/]+(/[^\\/]+)*$)"_s};
    if (!sound.match(name).hasMatch())
        return tr("A category cannot be called so: %1").arg(name);
    if (const QString wrong = Adding::wrongFolder(options); !wrong.isEmpty())
        return wrong;
    m_categories.insert(name, options);
    show(m_all);
    return {};
}

QVariantMap DemoList::categoryOptions(const QString &name) const
{
    QVariantMap options = m_categories.value(name);
    options.insert(u"folder"_s, options.value(u"folder"_s).toString());
    options.insert(u"limits"_s, whole(options.value(u"limits"_s).toMap()));
    return options;
}

void DemoList::removeCategory(const QString &name)
{
    m_categories.remove(name);
    for (Torrent &torrent : m_all)
    {
        if (torrent.category == name)
            torrent.category.clear();
    }
    show(m_all);
}

QString DemoList::addTag(const QString &name)
{
    const QString tag = name.trimmed();
    if (tag.isEmpty() || tag.contains(u','))
        return tr("A tag cannot be called so: %1").arg(name);
    if (!m_tags.contains(tag))
        m_tags.append(tag);
    show(m_all);
    return {};
}

void DemoList::removeTag(const QString &name)
{
    m_tags.removeAll(name);
    for (Torrent &torrent : m_all)
        torrent.tags.removeAll(name);
    show(m_all);
}

QString DemoList::textOf(const int id, const QString &what) const
{
    const Torrent *torrent = find(id);
    return !torrent ? QString() : what == u"magnet" ? u"magnet:?xt=urn:btih:"_s + torrent->hashV1 : torrent->hashV1;
}

QString DemoList::placeOf(int, const QString &path) const { return QDir::homePath() + u"/made up/"_s + path; }
QString DemoList::contentOf(int) const { return QDir::homePath(); }

QVariantMap DemoList::moreDetails(const int id) const
{
    return {{u"connections"_s, u"%1 (100)"_s.arg(id % 60)}, {u"wasted"_s, TorrentModel::bytes(id * 1024)}, {u"pieces"_s, u"900 × 16 MiB"_s}
        , {u"creator"_s, u"mktorrent 1.1"_s}, {u"comment"_s, m_limits.value(id).value(u"comment"_s, u"Made up, like all the others"_s)}};
}

QStringList DemoList::trackerUrls(const int id) const
{
    if (const auto changed = m_trackerUrls.constFind(id); changed != m_trackerUrls.cend())
        return *changed;
    QStringList urls;
    if (const Torrent *torrent = find(id))
    {
        for (const QString &host : torrent->trackers)
            urls.append(u"udp://%1:1337/announce"_s.arg(host));
    }
    return urls;
}

void DemoList::askFor(const int id, const QString &kind)
{
    const Torrent *torrent = find(id);
    if (!torrent)
        return;
    QVariantList lines;
    QRandomGenerator random {quint32(id)};
    if (kind == u"trackers")
    {
        for (const QString &one : {u"DHT"_s, u"PeX"_s, u"LSD"_s})
            lines.append(line(one, {one, {}, tr("Works")}, {one, -1, 0}, true));
        int tier = 0;
        for (const QString &url : trackerUrls(id))
        {
            if (url.isEmpty())
            {
                ++tier;
                continue;
            }
            const int peers = random.bounded(300);
            lines.append(line(url, {url, QString::number(tier), tr("Works"), QString::number(peers), QString::number(peers / 2), QString::number(peers / 3), QString::number(peers * 9), {}, tr("%1 min").arg(12), {}}
                , {url, tier, 0, peers, peers / 2, peers / 3, peers * 9, QString(), 720, 0}));
        }
        tell(id, kind, lines);
    }
    else if (kind == u"peers")
    {
        for (int i = 0; i < 40; ++i)
        {
            const QString address = u"192.0.2.%1"_s.arg(i + 1);
            const double progress = random.bounded(1.0);
            const int down = random.bounded(2'000'000);
            if (!m_banned.contains(address))
                lines.append(line(address + u":6881"_s, {address, u"6881"_s, u"μTP"_s, u"d E P"_s, u"Another client %1"_s.arg(i % 7), TorrentModel::percent(progress), TorrentModel::speed(down), {}, TorrentModel::bytes(down * 9LL), TorrentModel::bytes(0), TorrentModel::percent(0.5), {}}
                    , {i, 6881, 0, QString(), i % 7, progress, down, 0, down * 9LL, 0, 0.5, QString()}));
        }
        tell(id, kind, lines);
    }
    else if (kind == u"webSeeds")
    {
        for (const QString &url : m_webSeeds.value(id))
            lines.append(line(url, {url}, {url}));
        tell(id, kind, lines);
    }
    else if (kind == u"pieces")
    {
        QList<float> pieces;
        QList<float> spread;
        for (int i = 0; i < 900; ++i)
        {
            const bool here = random.bounded(1.0) < torrent->progress;
            pieces.append(here ? 1 : torrent->down > 0 && random.bounded(60) == 0 ? -1 : 0);
            spread.append(float(random.bounded(4) + (i / 90) % 4));
        }
        tellPieces(id, pieces, torrent->progress < 1 ? spread : QList<float>());
    }
}

QString DemoList::addLines(const QString &kind, const QString &text)
{
    if (const QString wrong = wrongAddress(kind, text); !wrong.isEmpty())
        return wrong;
    for (const int id : selectedIds())
    {
        if (kind == u"trackers")
        {
            QStringList urls = trackerUrls(id);
            for (const QString &one : text.split(u'\n'))
            {
                if (const QString url = one.trimmed(); url.isEmpty() || !urls.contains(url))
                    urls.append(url);
            }
            m_trackerUrls[id] = urls;
        }
        else if (kind == u"webSeeds")
        {
            for (const QString &one : linesOf(text))
            {
                if (!m_webSeeds.value(id).contains(one))
                    m_webSeeds[id].append(one);
            }
        }
    }
    askFor(currentId(), kind);
    return {};
}

void DemoList::removeLines(const QString &kind, const QStringList &ids)
{
    const int id = currentId();
    if (id == 0)
        return;
    if (kind == u"trackers")
    {
        QStringList urls = trackerUrls(id);
        urls.removeIf([&](const QString &url) { return ids.contains(url); });
        m_trackerUrls[id] = urls;
    }
    else if (kind == u"webSeeds")
    {
        m_webSeeds[id].removeIf([&](const QString &url) { return ids.contains(url); });
    }
    else if (kind == u"peers")
    {
        for (const QString &one : ids)
            m_banned.insert(one.section(u':', 0, 0));
    }
    askFor(id, kind);
}

QString DemoList::trackersText() const { return trackerUrls(currentId()).join(u'\n'); }

QString DemoList::setTrackersText(const QString &text)
{
    if (const QString wrong = wrongAddress(u"trackers"_s, text); !wrong.isEmpty())
        return wrong;
    if (const int id = currentId())
        m_trackerUrls[id] = text.trimmed().split(u'\n');
    askFor(currentId(), u"trackers"_s);
    return {};
}
