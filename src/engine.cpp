#include "engine.h"

#include <QDir>

using namespace Qt::Literals;

Engine::Engine(QObject *parent)
    : QObject(parent)
    , m_counts(TorrentModel::FilterCount, 0)
{
    connect(&m_selection, &RowSelection::changed, this, &Engine::refreshFiles);
    connect(&m_files, &FileModel::asked, this, [this](const QList<int> &files, const int priority)
    {
        if (m_filesOf == 0)
            return;
        setFilePriority(m_filesOf, files, priority);
        refreshFiles();
    });
}

QString Engine::down() const { return TorrentModel::tr("%1/s").arg(TorrentModel::bytes(m_down)); }
QString Engine::up() const { return TorrentModel::tr("%1/s").arg(TorrentModel::bytes(m_up)); }

void Engine::addFiles(const QList<QUrl> &files, const bool choose)
{
    for (const QUrl &file : files)
        add(file.isLocalFile() ? file.toLocalFile() : file.toString(), choose);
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
    refreshFiles();
    emit updated();

    for (const int id : QSet<int>(m_choosing))
    {
        const int row = m_model.rowOf(id);
        if (row < 0)
            continue;
        m_choosing.remove(id);
        m_selection.click(row, false, false);
        emit chooseFiles();
    }
}

void Engine::letChoose(const int id) { m_choosing.insert(id); }

void Engine::setFollowFiles(const bool follow)
{
    if (follow == m_followFiles)
        return;
    m_followFiles = follow;
    refreshFiles();
    emit followFilesChanged();
}

void Engine::refreshFiles()
{
    const int row = m_selection.currentRow();
    const int id = m_followFiles && m_selection.count() > 0 && row >= 0 && row < m_model.rowCount() ? m_model.at(row).id : 0;
    const QList<TorrentFileState> states = id ? fileStatesOf(id) : QList<TorrentFileState>();
    // The files of a magnet link come later than the torrent.
    if (id != m_filesOf || states.size() != m_files.files())
    {
        m_filesOf = id;
        m_files.setFiles(id ? filesOf(id) : QList<TorrentFile>());
    }
    m_files.setStates(states);
}

QString Engine::change(const QVariantMap &settings)
{
    const auto within = [&](const QString &name, const double least, const double most)
    {
        bool number = false;
        const double value = settings.value(name).toDouble(&number);
        return number && value >= least && value <= most;
    };
    // More does not fit into what the engine reckons with.
    constexpr int mostSpeed = 2'000'000;
    if (const QString folder = settings.value(u"folder"_s).toString(); !QDir::isAbsolutePath(folder) || !QFileInfo(folder).isDir())
        return tr("There is no such folder: %1").arg(folder);
    if (!within(u"port"_s, 1, 65535))
        return tr("The port must be a number from 1 to 65535");
    if (!within(u"downloadLimit"_s, 0, mostSpeed) || !within(u"uploadLimit"_s, 0, mostSpeed))
        return tr("A speed must be a number from 0 to %1").arg(mostSpeed);
    if (!within(u"active"_s, 0, 10'000))
        return tr("Downloads at a time must be a number from 0 to 10000");
    if (!within(u"ratio"_s, 0, 9998))
        return tr("The ratio must be a number from 0 to 9998");
    return apply(settings);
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
