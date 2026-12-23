#include "demo.h"

#include <QDateTime>
#include <QDir>
#include <QSet>

using namespace Qt::Literals;
using State = Torrent::State;

Demo::Demo(const int count, QObject *parent)
    : Engine(parent)
{
    m_settings = {{u"folder"_s, QDir::homePath()}, {u"downloadLimit"_s, 0}, {u"uploadLimit"_s, 0}, {u"port"_s, 6881}, {u"forwarding"_s, true}
        , {u"dht"_s, true}, {u"pex"_s, true}, {u"lsd"_s, true}, {u"ratio"_s, 0.0}, {u"active"_s, 0}};
    m_all.reserve(count);
    for (int i = 0; i < count; ++i)
        m_all.append(make());
    show(m_all);
    setReady();
    connect(&m_timer, &QTimer::timeout, this, &Demo::tick);
    m_timer.start(1000);
}

Torrent Demo::make()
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
    torrent.ratio = m_random.bounded(4.0);
    torrent.added = QDateTime(QDate(2026, 12, 23), QTime(15, 0)).toSecsSinceEpoch() - m_random.bounded(200 * 86400);
    return torrent;
}

void Demo::tick()
{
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
            }
        }
        if (torrent.up > 0)
            torrent.up = std::max<qint64>(1'000, torrent.up + m_random.bounded(-50'000, 50'000));
    }
    show(m_all);
}

void Demo::add(const QString &source, const bool choose)
{
    m_all.append(make());
    if (choose)
    {
        m_all.last().state = State::Stopped;
        m_all.last().progress = 0;
        m_all.last().down = m_all.last().up = 0;
        letChoose(m_all.last().id);
    }
    if (!source.isEmpty())
        m_all.last().name = source;
    m_all.last().added = QDateTime::currentSecsSinceEpoch();
    show(m_all);
}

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

QString Demo::apply(const QVariantMap &settings)
{
    m_settings = settings;
    return {};
}
