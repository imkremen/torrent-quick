#include "demo.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QSet>

using namespace Qt::Literals;
using State = Torrent::State;

Demo::Demo(const int count, QObject *parent)
    : Engine(parent)
{
    m_settings = {{u"folder"_s, QDir::homePath()}, {u"downloadLimit"_s, 0}, {u"uploadLimit"_s, 0}, {u"queueing"_s, false}, {u"active"_s, 3}, {u"ratio"_s, -1.0}, {u"port"_s, 6881}, {u"lsd"_s, true}, {u"trackers"_s, QString()}};
    m_all.reserve(count);
    for (int i = 0; i < count; ++i)
        m_all.append(invent());
    show(m_all);
    setReady();
    connect(&m_timer, &QTimer::timeout, this, &Demo::tick);
    m_timer.start(1000);
}

Torrent Demo::invent()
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

void Demo::tick()
{
    if (m_paused)
        return;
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
    speeds()->add({down * 1.05f, up * 1.06f, down, up, down * 0.03f, up * 0.04f, 9000, 7000, 300, 200});
    show(m_all);
}

void Demo::add(const QString &source, const QVariantMap &) { put(source, true); }

void Demo::put(const QString &source, const bool start)
{
    m_all.append(invent());
    if (!start)
    {
        m_all.last().state = State::Stopped;
        m_all.last().progress = 0;
        m_all.last().down = m_all.last().up = 0;
    }
    if (!source.isEmpty())
        m_all.last().name = source;
    m_all.last().added = QDateTime::currentSecsSinceEpoch();
    show(m_all);
}

void Demo::look(const QString &source)
{
    if (source.startsWith(u"wrong"))
    {
        emit looked({{u"source"_s, source}, {u"problem"_s, tr("Could not add %1: %2").arg(source, u"pretended"_s)}});
        return;
    }
    m_looked = source;
    m_newPriorities = {1, 1, 1, 0};
    newFiles()->setFiles({{u"Film/Film.mkv"_s, 4'000'000'000}, {u"Film/Subtitles/English.srt"_s, 90'000}, {u"Film/Subtitles/Ukrainian.srt"_s, 95'000}, {u"Film/Sample.mkv"_s, 30'000'000}});
    setNewPriority({}, 0);
    emit looked({{u"source"_s, source}, {u"name"_s, source}, {u"known"_s, true}, {u"size"_s, TorrentModel::bytes(4'030'185'000)}, {u"hash"_s, u"0123456789abcdef0123456789abcdef01234567"_s}, {u"date"_s, u"23.12.2026"_s}, {u"comment"_s, u"Made up"_s}});
}

void Demo::setNewPriority(const QList<int> &files, const int priority)
{
    QList<TorrentFileState> states;
    for (const int file : files)
        m_newPriorities[file] = priority;
    for (const int one : std::as_const(m_newPriorities))
        states.append({0, one});
    newFiles()->setStates(states);
}

QString Demo::addLooked(const QVariantMap &options)
{
    put(options.value(u"name"_s, m_looked).toString(), options.value(u"start"_s, true).toBool());
    m_all.last().category = options.value(u"category"_s).toString();
    m_all.last().tags = options.value(u"tags"_s).toStringList();
    show(m_all);
    return {};
}

QVariantMap Demo::usualOptions() const { return {{u"folder"_s, m_settings.value(u"folder"_s)}, {u"start"_s, true}, {u"stopAt"_s, 0}, {u"layout"_s, 0}, {u"unfinished"_s, false}, {u"top"_s, false}, {u"managed"_s, false}}; }

void Demo::changeSelected(const std::function<void (Torrent &)> &change)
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

void Demo::startSelected()
{
    changeSelected([](Torrent &torrent)
    {
        if (torrent.state != State::Stopped)
            return;
        torrent.state = torrent.progress >= 1 ? State::Seeding : State::Downloading;
        torrent.down = torrent.progress >= 1 ? 0 : 1'000'000;
    });
}

void Demo::stopSelected()
{
    changeSelected([](Torrent &torrent)
    {
        torrent.state = State::Stopped;
        torrent.down = torrent.up = torrent.seeds = torrent.peers = 0;
    });
}

void Demo::removeSelected(bool)
{
    const QList<int> selected = selectedIds();
    const QSet<int> ids {selected.cbegin(), selected.cend()};
    m_all.removeIf([&](const Torrent &torrent) { return ids.contains(torrent.id); });
    show(m_all);
}

QList<TorrentFile> Demo::filesOf(const int id) const
{
    const auto torrent = std::ranges::find(m_all, id, &Torrent::id);
    if (torrent == m_all.cend())
        return {};
    if (id % 3)
        return {{torrent->name, torrent->size}};
    QList<TorrentFile> files;
    for (int part = 1; part <= 12; ++part)
        files.append({u"%1/Part %2/%3.bin"_s.arg(torrent->name).arg((part - 1) / 4 + 1).arg(part), torrent->size / 13});
    files.append({torrent->name + u"/Read me.txt"_s, torrent->size - torrent->size / 13 * 12});
    return files;
}

QList<TorrentFileState> Demo::fileStatesOf(const int id) const
{
    const auto torrent = std::ranges::find(m_all, id, &Torrent::id);
    if (torrent == m_all.cend())
        return {};
    const QHash<int, int> priorities = m_priorities.value(id);
    QList<TorrentFileState> states;
    const int count = id % 3 ? 1 : 13;
    // The first ones are done first.
    for (int file = 0; file < count; ++file)
        states.append({std::clamp(torrent->progress * count - file, 0.0, 1.0), priorities.value(file, FileModel::Normal)});
    return states;
}

void Demo::setFilePriority(const int id, const QList<int> &files, const int priority)
{
    for (const int file : files)
        m_priorities[id][file] = priority;
}

QList<Setting> Demo::settingList() const
{
    using Kind = Setting::Kind;
    QList<Setting> list;
    const auto add = [&](const QString &page, const QString &group, const Kind kind, const QString &key, const QString &name, const double most = 0, const QString &needs = {})
    {
        list.append({key, page, group, name, {}, kind, key == u"port" ? 1.0 : 0.0, most, key == u"ratio", needs, {}, [this, key] { return m_settings.value(key); }, {}});
    };
    add(tr("Downloads"), tr("Where files go"), Kind::Folder, u"folder"_s, tr("Folder for new torrents"));
    add(tr("Speed"), tr("Limits"), Kind::Number, u"downloadLimit"_s, tr("Download, at most"), 2'000'000);
    add(tr("Speed"), tr("Limits"), Kind::Number, u"uploadLimit"_s, tr("Upload, at most"), 2'000'000);
    add(tr("Queue and seeding"), tr("Queue"), Kind::Switch, u"queueing"_s, tr("Torrents wait for each other"));
    add(tr("Queue and seeding"), tr("Queue"), Kind::Number, u"active"_s, tr("Downloads at a time"), 10'000, u"queueing"_s);
    add(tr("Queue and seeding"), tr("Seeding"), Kind::Real, u"ratio"_s, tr("Seed up to a ratio of"), 9998);
    add(tr("Network"), tr("Connections"), Kind::Number, u"port"_s, tr("Port"), 65535);
    add(tr("Network"), tr("Finding peers"), Kind::Switch, u"lsd"_s, tr("Find peers in the local network"));
    add(tr("Network"), tr("Finding peers"), Kind::Lines, u"trackers"_s, tr("Trackers for new torrents"));
    return list;
}

QString Demo::apply(const QList<Setting> &changed, const QVariantMap &values)
{
    for (const Setting &setting : changed)
        m_settings[setting.key] = values.value(setting.key);
    return {};
}

void Demo::act(const Engine::Action action)
{
    if (action == ForceStart)
        startSelected();
    if (action == Recheck)
        changeSelected([](Torrent &torrent) { torrent.state = State::Checking; });
}

QVariantMap Demo::optionsOfSelected() const
{
    const QList<int> ids = selectedIds();
    const auto some = [&](const auto &has)
    {
        const auto count = std::ranges::count_if(ids, has);
        return count == 0 ? 0 : count == ids.size() ? 2 : 1;
    };
    QVariantMap result {{u"metadata"_s, true}, {u"queueing"_s, m_settings.value(u"queueing"_s).toBool()}};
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

void Demo::setOption(const QString &name, const bool on)
{
    for (const int id : selectedIds())
        on ? void(m_options[name].insert(id)) : void(m_options[name].remove(id));
}

void Demo::rename(const QString &name)
{
    const int id = torrents()->at(selection()->currentRow()).id;
    std::ranges::find(m_all, id, &Torrent::id)->name = name;
    show(m_all);
}

void Demo::moveTo(const QString &) {}
void Demo::exportTo(const QString &) {}
void Demo::setCategory(const QString &name) { changeSelected([&](Torrent &torrent) { torrent.category = name; }); }

void Demo::setTag(const QString &name, const bool on)
{
    changeSelected([&](Torrent &torrent)
    {
        torrent.tags.removeAll(name);
        if (on)
            torrent.tags.append(name);
    });
}

QString Demo::putCategory(const QString &name, const QVariantMap &options)
{
    m_categories.insert(name, options.value(u"folder"_s).toString());
    show(m_all);
    return {};
}

QVariantMap Demo::categoryOptions(const QString &name) const { return {{u"folder"_s, m_categories.value(name)}}; }

void Demo::removeCategory(const QString &name)
{
    m_categories.remove(name);
    for (Torrent &torrent : m_all)
    {
        if (torrent.category == name)
            torrent.category.clear();
    }
    show(m_all);
}

QString Demo::addTag(const QString &name)
{
    if (!m_tags.contains(name))
        m_tags.append(name);
    show(m_all);
    return {};
}

void Demo::removeTag(const QString &name)
{
    m_tags.removeAll(name);
    for (Torrent &torrent : m_all)
        torrent.tags.removeAll(name);
    show(m_all);
}

bool Demo::isPaused() const { return m_paused; }
bool Demo::isSlow() const { return m_slow; }

void Demo::setPaused(const bool paused)
{
    m_paused = paused;
    emit modeChanged();
}

void Demo::setSlow(const bool slow)
{
    m_slow = slow;
    emit modeChanged();
}

QStringList Demo::categoryNames() const { return m_categories.keys(); }
QStringList Demo::tagNames() const { return m_tags; }
QString Demo::textOf(const int id, const QString &what) const { return what + u' ' + QString::number(id); }
QString Demo::contentOf(int) const { return QDir::homePath(); }

QVariantMap Demo::moreDetails(const int id) const
{
    return {{u"connections"_s, u"%1 (100)"_s.arg(id % 60)}, {u"wasted"_s, TorrentModel::bytes(id * 1024)}, {u"pieces"_s, u"900 × 16 MiB"_s}
        , {u"creator"_s, u"mktorrent 1.1"_s}, {u"comment"_s, u"Made up, like all the others"_s}};
}

QStringList Demo::trackerUrls(const int id) const
{
    if (const auto changed = m_trackerUrls.constFind(id); changed != m_trackerUrls.cend())
        return *changed;
    QStringList urls;
    for (const QString &host : std::ranges::find(m_all, id, &Torrent::id)->trackers)
        urls.append(u"udp://%1:1337/announce"_s.arg(host));
    return urls;
}

void Demo::askFor(const int id, const QString &kind)
{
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
        const Torrent &torrent = *std::ranges::find(m_all, id, &Torrent::id);
        QList<float> pieces;
        QList<float> spread;
        for (int i = 0; i < 900; ++i)
        {
            const bool here = random.bounded(1.0) < torrent.progress;
            pieces.append(here ? 1 : torrent.down > 0 && random.bounded(60) == 0 ? -1 : 0);
            spread.append(float(random.bounded(4) + (i / 90) % 4));
        }
        tellPieces(id, pieces, torrent.progress < 1 ? spread : QList<float>());
    }
}

QString Demo::addLines(const QString &kind, const QString &text)
{
    const QStringList lines = text.split(u'\n', Qt::SkipEmptyParts);
    for (const int id : selectedIds())
    {
        if (kind == u"trackers")
        {
            for (const QString &one : lines)
            {
                if (!one.contains(u"://"))
                    return tr("This is not the address of a tracker: %1").arg(one);
            }
            m_trackerUrls[id] = trackerUrls(id) + lines;
        }
        else if (kind == u"webSeeds")
        {
            m_webSeeds[id] += lines;
        }
    }
    return {};
}

void Demo::removeLines(const QString &kind, const QStringList &ids)
{
    const int id = currentId();
    if (kind == u"trackers")
    {
        QStringList urls = trackerUrls(id);
        urls.removeIf([&](const QString &url) { return ids.contains(url); });
        m_trackerUrls[id] = urls;
    }
    else if (kind == u"webSeeds")
        m_webSeeds[id].removeIf([&](const QString &url) { return ids.contains(url); });
    else
        for (const QString &one : ids)
            m_banned.insert(one.section(u':', 0, 0));
    askFor(id, kind);
}

void Demo::askTrackers(const QStringList &) {}
QString Demo::trackersText() const { return trackerUrls(currentId()).join(u'\n'); }

QString Demo::setTrackersText(const QString &text)
{
    m_trackerUrls[currentId()] = text.split(u'\n');
    return {};
}

QVariantList Demo::journal(const QString &kind) const
{
    QVariantList lines;
    const QStringList levels {tr("Usual"), tr("Note"), tr("Warning"), tr("Error")};
    for (int at = 0; at < 30; ++at)
    {
        const QString time = u"2026-12-23 10:%1"_s.arg(at, 2, 10, QChar(u'0'));
        const int level = at % 7 == 3 ? 2 : at % 11 == 5 ? 3 : at % 2;
        const QStringList cells = kind == u"peers" ? QStringList {time, u"192.0.2.%1"_s.arg(at), tr("Banned by hand")} : QStringList {time, levels.at(level), tr("Something has happened, number %1").arg(at)};
        lines.append(QVariantMap {{u"id"_s, QString::number(at)}, {u"fixed"_s, false}, {u"level"_s, level}, {u"cells"_s, cells}, {u"keys"_s, QVariantList {at, cells.at(1), cells.at(2)}}});
    }
    return lines;
}

QVariantList Demo::statistics() const
{
    return {QVariantMap {{u"name"_s, tr("Of all time")}}, QVariantMap {{u"name"_s, tr("Downloaded")}, {u"value"_s, u"1.4 TiB"_s}}, QVariantMap {{u"name"_s, tr("Uploaded")}, {u"value"_s, u"2.1 TiB"_s}}
        , QVariantMap {{u"name"_s, tr("Ratio")}, {u"value"_s, u"1.50"_s}}};
}

void Demo::lock()
{
    m_locked = hasPassword();
    emit lockedChanged();
}

bool Demo::unlock(const QString &password)
{
    if (password != m_password)
        return false;
    m_locked = false;
    emit lockedChanged();
    return true;
}
