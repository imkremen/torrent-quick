#include "engine.h"

using namespace Qt::Literals;

Engine::Engine(QObject *parent)
    : QObject(parent)
    , m_counts(TorrentModel::FilterCount, 0)
{
}

QString Engine::down() const { return TorrentModel::tr("%1/s").arg(TorrentModel::bytes(m_down)); }
QString Engine::up() const { return TorrentModel::tr("%1/s").arg(TorrentModel::bytes(m_up)); }

void Engine::addFiles(const QList<QUrl> &files)
{
    for (const QUrl &file : files)
        add(file.isLocalFile() ? file.toLocalFile() : file.toString());
}

void Engine::show(const QList<Torrent> &torrents)
{
    m_model.update(torrents);
    m_counts.fill(0);
    m_down = m_up = 0;
    for (const Torrent &torrent : torrents)
    {
        for (int filter = 0; filter < TorrentModel::FilterCount; ++filter)
            m_counts[filter] += TorrentModel::passes(torrent, filter);
        m_down += torrent.down;
        m_up += torrent.up;
    }
    emit updated();
}

void Engine::setReady()
{
    if (m_ready)
        return;
    m_ready = true;
    emit readyChanged();
}

QList<int> Engine::selectedIds() const
{
    QList<int> ids;
    for (const QModelIndex &index : m_selection.selectedRows())
        ids.append(m_model.at(index.row()).id);
    return ids;
}

QVariantList Engine::moreDetails(int) const { return {}; }

QVariantMap Engine::details(const int row) const
{
    if (row < 0 || row >= m_model.rowCount())
        return {};
    const Torrent &torrent = m_model.at(row);
    const auto line = [&](const QString &name, const int column) -> QVariant
    {
        const QString text = m_model.index(row, column).data().toString();
        return QStringList {name, text.isEmpty() ? u"—"_s : text};
    };
    QVariantList fields {line(tr("Status"), TorrentModel::Status), line(tr("Size"), TorrentModel::Size), line(tr("Done"), TorrentModel::Progress)
        , line(tr("Time left"), TorrentModel::Eta), line(tr("Download"), TorrentModel::Down), line(tr("Upload"), TorrentModel::Up)
        , line(tr("Seeds"), TorrentModel::Seeds), line(tr("Peers"), TorrentModel::Peers), line(tr("Ratio"), TorrentModel::Ratio)
        , line(tr("Category"), TorrentModel::Category), line(tr("Added"), TorrentModel::Added)};
    fields.append(moreDetails(torrent.id));
    return {{u"name"_s, torrent.name}, {u"progress"_s, torrent.progress}, {u"state"_s, int(torrent.state)}, {u"fields"_s, fields}};
}
