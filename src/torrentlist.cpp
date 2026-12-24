#include "torrentlist.h"

#include <algorithm>

#include <QCollator>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QClipboard>
#include <QProcess>
#include <QUrl>

using namespace Qt::Literals;

TorrentList::TorrentList(QObject *parent)
    : QObject(parent)
    , m_counts(TorrentModel::FilterCount, 0)
{
    connect(&m_selection, &RowSelection::changed, this, &TorrentList::refreshFiles);
    // Selecting many rows with the keyboard tells of every one of them.
    connect(&m_selection, &RowSelection::changed, this, [this] { if (currentId() != m_followedOf && !m_followed.isEmpty()) refreshFollowed(); });
    m_looking.setInterval(1000);
    connect(&m_looking, &QTimer::timeout, this, &TorrentList::refreshFollowed);
    connect(&m_files, &FileModel::asked, this, [this](const QList<int> &files, const int priority)
    {
        if (m_filesOf == 0)
            return;
        setFilePriority(m_filesOf, files, priority);
        refreshFiles();
    });
}

QString TorrentList::down() const { return TorrentModel::rate(m_down); }

QString TorrentList::up() const { return TorrentModel::rate(m_up); }

void TorrentList::show(const QList<Torrent> &torrents)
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
    countGroups(torrents);
    refreshFiles();
    emit updated();
}

void TorrentList::setFollowed(const QString &what)
{
    if (what == m_followed)
        return;
    m_followed = what;
    refreshFiles();
    refreshFollowed();
    emit followedChanged();
}

int TorrentList::currentId() const
{
    const int row = m_selection.currentRow();
    return m_selection.count() > 0 && row >= 0 && row < m_model.rowCount() ? m_model.at(row).id : 0;
}

void TorrentList::refreshFollowed()
{
    const bool wanted = !m_followed.isEmpty() && m_followed != u"files";
    const int id = wanted ? currentId() : 0;
    if (id != m_followedOf || m_followed != m_followedBefore)
    {
        // Nothing of another torrent may stay while the answer is awaited.
        m_followedOf = id;
        m_followedBefore = m_followed;
        m_lines.clear();
        m_pieces.clear();
        m_spread.clear();
        emit linesChanged();
        emit piecesChanged();
    }
    if (id == 0)
    {
        m_looking.stop();
        return;
    }
    if (!m_looking.isActive())
        m_looking.start();
    askFor(id, m_followed);
}

QVariantMap TorrentList::line(const QString &id, const QStringList &cells, const QVariantList &keys, const bool fixed)
{
    return {{u"id"_s, id}, {u"cells"_s, cells}, {u"keys"_s, keys}, {u"fixed"_s, fixed}};
}

void TorrentList::tell(const int id, const QString &kind, const QVariantList &lines)
{
    if (id != m_followedOf || kind != m_followed || lines == m_lines)
        return;
    m_lines = lines;
    emit linesChanged();
}

void TorrentList::tellPieces(const int id, const QList<float> &pieces, const QList<float> &spread)
{
    if (id != m_followedOf || m_followed != u"pieces" || (pieces == m_pieces && spread == m_spread))
        return;
    m_pieces = pieces;
    m_spread = spread;
    emit piecesChanged();
}

void TorrentList::readFilesAgain()
{
    m_filesStale = true;
    refreshFiles();
}

void TorrentList::refreshFiles()
{
    // They stay while something else is looked at, with the folders somebody has opened.
    if (m_followed != u"files" && !m_filesStale)
        return;
    const int row = m_selection.currentRow();
    const int id = m_selection.count() > 0 && row >= 0 && row < m_model.rowCount() ? m_model.at(row).id : 0;
    const QList<TorrentFileState> states = id ? fileStatesOf(id) : QList<TorrentFileState>();
    // The files of a magnet link come later than the torrent.
    if (id != m_filesOf || m_filesStale || states.size() != m_files.files())
    {
        m_filesOf = id;
        m_files.setFiles(id ? filesOf(id) : QList<TorrentFile>());
        m_filesStale = false;
    }
    m_files.setStates(states);
}

void TorrentList::countGroups(const QList<Torrent> &torrents)
{
    QHash<QString, int> categories;
    QHash<QString, int> tags;
    int withoutTag = 0;
    for (const Torrent &torrent : torrents)
    {
        ++categories[torrent.category];
        withoutTag += torrent.tags.isEmpty();
        for (const QString &tag : torrent.tags)
            ++tags[tag];
    }
    const QCollator order = TorrentModel::collator();
    QHash<QString, int> trackers;
    int troubles[3] {};
    int withoutTracker = 0;
    for (const Torrent &torrent : torrents)
    {
        withoutTracker += torrent.trackers.isEmpty();
        for (const QString &tracker : torrent.trackers)
            ++trackers[tracker];
        for (int bit = 0; bit < 3; ++bit)
            troubles[bit] += (torrent.trackerTrouble >> bit) & 1;
    }
    const auto list = [&](QStringList names, const QHash<QString, int> &counts, const int without)
    {
        names.removeAll(QString());
        std::ranges::sort(names, [&](const QString &a, const QString &b) { return order.compare(a, b) < 0; });
        QVariantList result {QVariantMap {{u"name"_s, QString()}, {u"count"_s, without}, {u"filter"_s, u"="_s}}};
        for (const QString &name : std::as_const(names))
            result.append(QVariantMap {{u"name"_s, name}, {u"count"_s, counts.value(name)}, {u"filter"_s, u'=' + name}});
        return result;
    };
    const QVariantList nextCategories = list(categoryNames(), categories, categories.value({}));
    const QVariantList nextTags = list(tagNames(), tags, withoutTag);
    QVariantList nextTrackers = list(trackers.keys(), trackers, withoutTracker);
    for (int bit = 2; bit >= 0; --bit)
        nextTrackers.insert(1, QVariantMap {{u"name"_s, QString()}, {u"count"_s, troubles[bit]}, {u"filter"_s, u'!' + QString::number(1 << bit)}});
    if (nextCategories == m_categories && nextTags == m_tags && nextTrackers == m_trackers)
        return;
    m_trackers = nextTrackers;
    m_categories = nextCategories;
    m_tags = nextTags;
    // A filter by something that is gone would show nothing for ever.
    const auto gone = [](const QString &filter, const QVariantList &all)
    {
        return filter.size() > 1 && filter.startsWith(u'=') && std::ranges::none_of(all, [&](const QVariant &one) { return one.toMap().value(u"name"_s).toString() == QStringView(filter).sliced(1); });
    };
    const auto left = [&](const QString &filters, const QVariantList &all)
    {
        QStringList lines = filters.split(u'\n');
        lines.removeIf([&](const QString &one) { return gone(one, all); });
        return lines.join(u'\n');
    };
    m_model.setCategory(left(m_model.category(), m_categories));
    m_model.setTracker(left(m_model.tracker(), m_trackers));
    m_model.setTag(left(m_model.tag(), m_tags));
    emit groupsChanged();
}

QString TorrentList::sizeOf(const bool selected) const
{
    qint64 whole = 0;
    qint64 there = 0;
    const auto add = [&](const int row)
    {
        const Torrent &torrent = m_model.at(row);
        whole += torrent.size;
        there += qint64(double(torrent.size) * torrent.progress);
    };
    if (selected)
    {
        for (const QModelIndex &index : m_selection.selectedRows())
            add(index.row());
    }
    else
    {
        for (int row = 0; row < m_model.rowCount(); ++row)
            add(row);
    }
    const QString all = TorrentModel::bytes(whole);
    const QString now = TorrentModel::bytes(there);
    return now == all ? all : tr("%1 of %2").arg(now, all);
}

void TorrentList::copy(const QString &what) const
{
    QStringList lines;
    for (const QModelIndex &index : m_selection.selectedRows())
    {
        const Torrent &torrent = m_model.at(index.row());
        lines.append(what == u"name" ? torrent.name : textOf(torrent.id, what));
    }
    QGuiApplication::clipboard()->setText(lines.join(u'\n'));
}

namespace
{
    void showInFolder(const QFileInfo &file)
    {
#if defined(Q_OS_WIN)
        if (file.exists())
        {
            // The Explorer wants its argument in a way of its own.
            QProcess explorer;
            explorer.setProgram(u"explorer.exe"_s);
            explorer.setNativeArguments(u"/select,\"%1\""_s.arg(QDir::toNativeSeparators(file.absoluteFilePath())));
            explorer.startDetached();
            return;
        }
#elif defined(Q_OS_MACOS)
        if (file.exists())
        {
            QProcess::startDetached(u"/usr/bin/open"_s, {u"-R"_s, file.absoluteFilePath()});
            return;
        }
#endif
        QDesktopServices::openUrl(QUrl::fromLocalFile(file.absolutePath()));
    }
}

void TorrentList::openFolder() const
{
    const int row = m_selection.currentRow();
    if (row >= 0 && row < m_model.rowCount())
        showInFolder(QFileInfo(contentOf(m_model.at(row).id)));
}

void TorrentList::openContent()
{
    const int row = m_selection.currentRow();
    if (row < 0 || row >= m_model.rowCount())
        return;
    const QString content = contentOf(m_model.at(row).id);
    if (!QFileInfo::exists(content))
        emit failed(tr("This is not there yet: %1").arg(QDir::toNativeSeparators(content)));
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(content));
}

void TorrentList::openFile(const int row, const bool inFolder)
{
    const QString place = m_filesOf ? placeOf(m_filesOf, m_files.pathOf(row)) : QString();
    if (place.isEmpty())
        return;
    if (inFolder)
        showInFolder(QFileInfo(place));
    else if (!QFileInfo::exists(place))
        emit failed(tr("This is not there yet: %1").arg(QDir::toNativeSeparators(place)));
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(place));
}

QList<int> TorrentList::selectedIds() const
{
    QList<int> ids;
    for (const QModelIndex &index : m_selection.selectedRows())
        ids.append(m_model.at(index.row()).id);
    return ids;
}

QVariantMap TorrentList::details(const int row) const
{
    if (row < 0 || row >= m_model.rowCount())
        return {};
    using M = TorrentModel;
    const Torrent &torrent = m_model.at(row);
    const QVariantMap more = moreDetails(torrent.id);
    QVariantList fields;
    const auto add = [&](const QString &name, const QString &text) { fields.append(QStringList {name, text.isEmpty() ? u"—"_s : text}); };
    const auto column = [&](const int one) { return m_model.text(row, one); };
    const auto average = [&](const qint64 bytes) { return M::speed(torrent.timeActive > 0 ? bytes / torrent.timeActive : 0); };
    const auto with = [](const QString &text, const QString &inside) { return inside.isEmpty() ? text : u"%1 (%2)"_s.arg(text, inside); };

    for (const int one : {M::Status, M::Size, M::Progress, M::Eta, M::Down, M::Up})
        add(M::title(one), column(one));
    add(tr("Usual download"), average(torrent.downloaded));
    add(tr("Usual upload"), average(torrent.uploaded));
    add(M::title(M::Downloaded), with(column(M::Downloaded), tr("%1 now").arg(column(M::SessionDown))));
    add(M::title(M::Uploaded), with(column(M::Uploaded), tr("%1 now").arg(column(M::SessionUp))));
    for (const int one : {M::DownLimit, M::UpLimit, M::Seeds, M::Peers})
        add(M::title(one), column(one));
    add(tr("Connections"), more.value(u"connections"_s).toString());
    for (const int one : {M::Ratio, M::RatioLimit, M::Popularity, M::Availability, M::TimeActive, M::Reannounce, M::LastActivity, M::SeenComplete, M::Added, M::Finished, M::Created})
        add(M::title(one), column(one));
    add(tr("Wasted"), more.value(u"wasted"_s).toString());
    add(tr("Pieces"), more.value(u"pieces"_s).toString());
    for (const int one : {M::Private, M::Category, M::Tags})
        add(M::title(one), column(one));

    // These need the whole width, and somebody may want to copy them.
    QVariantList wide;
    const auto addWide = [&](const QString &name, const QString &text) { if (!text.isEmpty()) wide.append(QStringList {name, text}); };
    addWide(tr("Problem"), more.value(u"problem"_s).toString());
    for (const int one : {M::Folder, M::UnfinishedFolder, M::HashV1, M::HashV2})
        addWide(M::title(one), column(one));
    addWide(tr("Made with"), more.value(u"creator"_s).toString());
    addWide(tr("Comment"), more.value(u"comment"_s).toString());
    return {{u"name"_s, torrent.name}, {u"progress"_s, torrent.progress}, {u"state"_s, int(torrent.state)}, {u"fields"_s, fields}, {u"wide"_s, wide}};
}

QStringList TorrentList::linesOf(const QString &text)
{
    QStringList lines;
    for (const QString &one : text.split(u'\n'))
    {
        if (const QString trimmed = one.trimmed(); !trimmed.isEmpty())
            lines.append(trimmed);
    }
    return lines;
}

QString TorrentList::wrongAddress(const QString &kind, const QString &text)
{
    static const QStringList trackers {u"udp"_s, u"http"_s, u"https"_s, u"ws"_s, u"wss"_s};
    static const QStringList webSeeds {u"http"_s, u"https"_s};
    for (const QString &one : linesOf(text))
    {
        if (kind == u"peers")
        {
            const qsizetype colon = one.lastIndexOf(u':');
            bool isNumber = false;
            const int port = one.sliced(colon + 1).toInt(&isNumber);
            if (colon <= 0 || !isNumber || port <= 0 || port > 65535)
                return tr("This is not an address with a port: %1").arg(one);
            continue;
        }
        const QUrl url {one, QUrl::StrictMode};
        if (!url.isValid() || url.host().isEmpty() || !(kind == u"trackers" ? trackers : webSeeds).contains(url.scheme().toLower()))
            return (kind == u"trackers" ? tr("This is not the address of a tracker: %1") : tr("This is not the address of a web seed: %1")).arg(one);
    }
    return {};
}
