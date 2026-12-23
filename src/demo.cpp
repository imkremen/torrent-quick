#include "demo.h"

#include <QDateTime>
#include <QSet>

using namespace Qt::Literals;
using State = Torrent::State;

Demo::Demo(const int count, QObject *parent)
    : QObject(parent)
{
    m_all.reserve(count);
    for (int i = 0; i < count; ++i)
        m_all.append(make());
    publish();
    connect(&m_timer, &QTimer::timeout, this, &Demo::tick);
    m_timer.start(1000);
}

QString Demo::down() const { return TorrentModel::tr("%1/s").arg(TorrentModel::bytes(m_down)); }
QString Demo::up() const { return TorrentModel::tr("%1/s").arg(TorrentModel::bytes(m_up)); }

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
    publish();
}

void Demo::publish()
{
    m_model.update(m_all);
    m_counts.assign(TorrentModel::FilterCount, 0);
    m_down = m_up = 0;
    for (const Torrent &torrent : std::as_const(m_all))
    {
        for (int filter = 0; filter < TorrentModel::FilterCount; ++filter)
            m_counts[filter] += TorrentModel::passes(torrent, filter);
        m_down += torrent.down;
        m_up += torrent.up;
    }
    emit updated();
}

void Demo::add()
{
    m_all.append(make());
    m_all.last().added = QDateTime::currentSecsSinceEpoch();
    publish();
}

void Demo::changeSelected(const std::function<void (Torrent &)> &change)
{
    QSet<int> ids;
    for (const QModelIndex &index : m_selection.selectedRows())
        ids.insert(m_model.at(index.row()).id);
    for (Torrent &torrent : m_all)
    {
        if (ids.contains(torrent.id))
            change(torrent);
    }
    publish();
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

void Demo::removeSelected()
{
    QSet<int> ids;
    for (const QModelIndex &index : m_selection.selectedRows())
        ids.insert(m_model.at(index.row()).id);
    m_all.removeIf([&](const Torrent &torrent) { return ids.contains(torrent.id); });
    publish();
}

QVariantMap Demo::details(const int row) const
{
    if (row < 0 || row >= m_model.rowCount())
        return {};
    const Torrent &torrent = m_model.at(row);
    const auto cell = [&](const int column) { return m_model.index(row, column).data().toString(); };
    const auto or_ = [](const QString &text) { return text.isEmpty() ? u"—"_s : text; };
    return {{u"name"_s, torrent.name}, {u"progress"_s, torrent.progress}, {u"state"_s, int(torrent.state)}
        , {u"fields"_s, QVariantList {
            QStringList {tr("Status"), cell(TorrentModel::Status)}, QStringList {tr("Size"), cell(TorrentModel::Size)}
            , QStringList {tr("Done"), cell(TorrentModel::Progress)}, QStringList {tr("Time left"), or_(cell(TorrentModel::Eta))}
            , QStringList {tr("Download"), or_(cell(TorrentModel::Down))}, QStringList {tr("Upload"), or_(cell(TorrentModel::Up))}
            , QStringList {tr("Seeds"), cell(TorrentModel::Seeds)}, QStringList {tr("Peers"), cell(TorrentModel::Peers)}
            , QStringList {tr("Ratio"), cell(TorrentModel::Ratio)}, QStringList {tr("Category"), or_(cell(TorrentModel::Category))}
            , QStringList {tr("Added"), cell(TorrentModel::Added)}}}};
}
