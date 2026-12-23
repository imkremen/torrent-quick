#include "torrentmodel.h"

#include <algorithm>
#include <compare>
#include <limits>
#include <numeric>
#include <utility>

#include <QDateTime>
#include <QHash>
#include <QLocale>

TorrentModel::TorrentModel(QObject *parent)
    : QAbstractTableModel(parent)
    , m_order(ColumnCount)
    , m_collator(collator())
{
    std::iota(m_order.begin(), m_order.end(), 0);
}

QCollator TorrentModel::collator()
{
    // Without a language there are no rules for numbers, and 10 would come before 2.
    const QLocale own = QLocale().collation();
    QCollator result {own.language() == QLocale::C ? QLocale(QLocale::English) : own};
    result.setNumericMode(true);
    result.setCaseSensitivity(Qt::CaseInsensitive);
    return result;
}

int TorrentModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_rows.size()); }
int TorrentModel::columnCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : ColumnCount; }

QVariant TorrentModel::data(const QModelIndex &index, const int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};

    const Torrent &torrent = at(index.row());
    const int column = m_order.at(index.column());
    switch (role)
    {
    case Qt::DisplayRole:
        return text(torrent, column);
    case StateRole:
        return int(torrent.state);
    case ProgressRole:
        return torrent.progress;
    case NumericRole:
        return isNumeric(column);
    case ColumnRole:
        return column;
    }
    return {};
}

QVariant TorrentModel::headerData(const int section, const Qt::Orientation orientation, const int role) const
{
    if (orientation != Qt::Horizontal || section < 0 || section >= ColumnCount)
        return {};
    if (role == NumericRole)
        return isNumeric(m_order.at(section));
    if (role == ColumnRole)
        return m_order.at(section);
    return role == Qt::DisplayRole ? title(m_order.at(section)) : QVariant();
}

QString TorrentModel::title(const int column)
{
    const QString names[] = {tr("Name"), tr("Size"), tr("Progress"), tr("Status"), tr("Seeds"), tr("Peers")
        , tr("Download"), tr("Upload"), tr("Time left"), tr("Ratio"), tr("Category"), tr("Added")};
    return column >= 0 && column < ColumnCount ? names[column] : QString();
}

QHash<int, QByteArray> TorrentModel::roleNames() const
{
    return {{Qt::DisplayRole, "display"}, {StateRole, "torrentState"}, {ProgressRole, "progress"}, {NumericRole, "numeric"}, {ColumnRole, "kind"}};
}

int TorrentModel::rowOf(const int id) const
{
    const auto found = std::ranges::find(m_rows, id, &Row::id);
    return found == m_rows.cend() ? -1 : int(found - m_rows.cbegin());
}

void TorrentModel::update(const QList<Torrent> &torrents)
{
    const QList<Torrent> before = std::exchange(m_torrents, torrents);
    m_present = m_torrents.size();
    QHash<int, qsizetype> places;
    places.reserve(m_present);
    QList<Columns> changes(m_present); // by the place in m_torrents
    for (qsizetype i = 0; i < m_present; ++i)
        places.insert(m_torrents.at(i).id, i);
    for (Row &row : m_rows)
    {
        const auto place = places.constFind(row.id);
        if (place != places.cend())
        {
            changes[*place] = changed(before.at(row.at), m_torrents.at(*place));
            row.at = *place;
            continue;
        }
        // Removed ones are kept behind the others until their rows are gone, as views may still ask for them.
        m_torrents.append(before.at(row.at));
        row.at = m_torrents.size() - 1;
    }
    arrange();
    m_torrents.resize(m_present);

    // Only what is different is told: views look at every cell they are told of, which took Qt 6.12
    // 0.15 s a second for 3000 torrents. Neighbours with the same columns are told together.
    struct Change
    {
        int first;
        int last;
        Columns columns;
    };
    QList<Change> all;
    for (int row = 0; row < m_rows.size(); ++row)
    {
        const Columns columns = changes.at(m_rows.at(row).at);
        if (columns.last < columns.first)
            continue;
        if (!all.isEmpty() && all.last().last == row - 1 && all.last().columns == columns)
            all.last().last = row;
        else
            all.append({row, row, columns});
    }
    // Each telling has its price as well. From about here on it is cheaper to let views read again what they show.
    if (all.size() > 1000)
    {
        emit layoutAboutToBeChanged({}, VerticalSortHint);
        emit layoutChanged({}, VerticalSortHint);
        return;
    }
    for (const Change &change : std::as_const(all))
    {
        Columns places;
        for (int column = change.columns.first; column <= change.columns.last; ++column)
        {
            const int place = int(m_order.indexOf(column));
            places = {std::min(places.first, place), std::max(places.last, place)};
        }
        emit dataChanged(index(change.first, places.first), index(change.last, places.last));
    }
}

TorrentModel::Columns TorrentModel::changed(const Torrent &before, const Torrent &now)
{
    Columns columns;
    const auto note = [&](const bool different, const int first, const int last)
    {
        if (different)
            columns = {std::min(columns.first, first), std::max(columns.last, last)};
    };
    // The state gives the icon beside the name its shape and colours the progress.
    note(before.name != now.name || before.state != now.state, Name, Eta);
    note(before.size != now.size || before.progress != now.progress, Size, Eta);
    note(before.seeds != now.seeds, Seeds, Seeds);
    note(before.peers != now.peers, Peers, Peers);
    note(before.down != now.down, Down, Eta);
    note(before.up != now.up, Up, Up);
    note(before.ratio != now.ratio, Ratio, Ratio);
    note(before.category != now.category, Category, Category);
    note(before.added != now.added, Added, Added);
    return columns;
}

void TorrentModel::setFilter(const int filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    arrange();
    emit filterChanged();
}

void TorrentModel::setCategory(const QString &category)
{
    if (category == m_category)
        return;
    m_category = category;
    arrange();
    emit filterChanged();
}

void TorrentModel::setTag(const QString &tag)
{
    if (tag == m_tag)
        return;
    m_tag = tag;
    arrange();
    emit filterChanged();
}

void TorrentModel::setSearch(const QString &search)
{
    const QStringList words = search.split(u' ', Qt::SkipEmptyParts);
    if (words == m_words)
        return;
    m_words = words;
    arrange();
    emit searchChanged();
}

void TorrentModel::orderBy(const int column)
{
    // Numbers are mostly looked at from the greatest down, names from A on.
    const bool first = isNumeric(column) || column == Added;
    m_descending = column == m_column && m_descending == first ? !first : first;
    m_column = column;
    arrange();
    emit orderChanged();
}

void TorrentModel::setColumnOrder(const QList<int> &order)
{
    if (order == m_order || order.size() != ColumnCount || !std::ranges::is_permutation(order, m_order))
        return;
    // Selected are always whole rows, so what is kept by index may stay where it is.
    emit layoutAboutToBeChanged({}, HorizontalSortHint);
    m_order = order;
    emit layoutChanged({}, HorizontalSortHint);
    emit headerDataChanged(Qt::Horizontal, 0, ColumnCount - 1);
    emit columnOrderChanged();
}

void TorrentModel::readAgain(const int first, const int last)
{
    if (first >= 0 && first <= last && last < m_rows.size())
        emit dataChanged(index(first, 0), index(last, ColumnCount - 1));
}

void TorrentModel::arrange()
{
    const qsizetype shownBefore = m_rows.size();
    QList<bool> present(m_present, false);
    QList<Row> rows;
    QList<Row> gone;
    for (const Row &row : std::as_const(m_rows))
    {
        const bool stays = row.at < m_present && accepts(m_torrents.at(row.at));
        (stays ? rows : gone).append(row);
        if (stays)
            present[row.at] = true;
    }

    // Those that leave go to the end first and are then taken away in one piece.
    if (!gone.isEmpty())
    {
        const int left = int(rows.size());
        reorder(rows + gone);
        beginRemoveRows({}, left, int(m_rows.size()) - 1);
        m_rows.resize(left);
        endRemoveRows();
    }

    QList<Row> fresh;
    for (qsizetype i = 0; i < m_present; ++i)
    {
        if (!present.at(i) && accepts(m_torrents.at(i)))
            fresh.append({m_torrents.at(i).id, i});
    }
    if (!fresh.isEmpty())
    {
        beginInsertRows({}, int(m_rows.size()), int(m_rows.size() + fresh.size()) - 1);
        m_rows.append(fresh);
        endInsertRows();
    }

    const auto less = [this](const Row &left, const Row &right) { return before(left, right); };
    // Mostly the order still holds, and to see that is much cheaper than to sort.
    if (!std::ranges::is_sorted(std::as_const(m_rows), less))
    {
        rows = m_rows;
        std::ranges::sort(rows, less);
        reorder(rows);
    }
    if (m_rows.size() != shownBefore)
        emit shownChanged();
}

void TorrentModel::reorder(const QList<Row> &rows)
{
    if (rows == m_rows)
        return;
    emit layoutAboutToBeChanged({}, VerticalSortHint);
    const QModelIndexList from = persistentIndexList();
    QHash<int, int> places;
    if (!from.isEmpty())
    {
        places.reserve(rows.size());
        for (int row = 0; row < rows.size(); ++row)
            places.insert(rows.at(row).id, row);
    }
    QModelIndexList to;
    to.reserve(from.size());
    for (const QModelIndex &one : from)
        to.append(index(places.value(m_rows.at(one.row()).id), one.column()));
    m_rows = rows;
    changePersistentIndexList(from, to);
    emit layoutChanged({}, VerticalSortHint);
}

bool TorrentModel::passes(const Torrent &torrent, const int filter)
{
    using State = Torrent::State;
    switch (filter)
    {
    case Downloading: return torrent.progress < 1 && torrent.state != State::Stopped && torrent.state != State::Error;
    case Seeding: return torrent.state == State::Seeding;
    case Completed: return torrent.progress >= 1;
    case Running: return torrent.state != State::Stopped;
    case Stopped: return torrent.state == State::Stopped;
    case Active: return torrent.down > 0 || torrent.up > 0;
    case Checking: return torrent.state == State::Checking;
    case Errored: return torrent.state == State::Error;
    default: return true;
    }
}

bool TorrentModel::accepts(const Torrent &torrent) const
{
    return passes(torrent, m_filter)
        && (m_category.isEmpty() || torrent.category == QStringView(m_category).sliced(1))
        && (m_tag.isEmpty() || (m_tag.size() == 1 ? torrent.tags.isEmpty() : torrent.tags.contains(QStringView(m_tag).sliced(1))))
        && std::ranges::all_of(m_words, [&](const QString &word) { return torrent.name.contains(word, Qt::CaseInsensitive); });
}

bool TorrentModel::before(const Row &left, const Row &right) const
{
    const Torrent &a = m_torrents.at(left.at);
    const Torrent &b = m_torrents.at(right.at);
    const auto order = [&]() -> std::partial_ordering
    {
        switch (m_column)
        {
        case Name: return m_collator.compare(a.name, b.name) <=> 0;
        case Size: return a.size <=> b.size;
        case Progress: return a.progress <=> b.progress;
        case Status: return int(a.state) <=> int(b.state);
        case Seeds: return a.seeds <=> b.seeds;
        case Peers: return a.peers <=> b.peers;
        case Down: return a.down <=> b.down;
        case Up: return a.up <=> b.up;
        case Eta: return secondsLeft(a) <=> secondsLeft(b);
        case Ratio: return a.ratio <=> b.ratio;
        case Category: return m_collator.compare(a.category, b.category) <=> 0;
        default: return a.added <=> b.added;
        }
    }();
    // Equal rows need an order of their own, or they would jump at every update.
    if (order == 0)
        return a.id < b.id;
    return m_descending ? order > 0 : order < 0;
}

bool TorrentModel::isNumeric(const int column)
{
    switch (column)
    {
    case Name: case Progress: case Status: case Category: case Added:
        return false;
    default:
        return true;
    }
}

QString TorrentModel::bytes(const qint64 count) { return count < 1024 ? tr("%1 B").arg(count) : QLocale().formattedDataSize(count, 1); }
QString TorrentModel::percent(const double progress)
{
    return QLocale().toString(std::floor(progress * 1000) / 10, 'f', progress >= 1 ? 0 : 1) + u'%';
}

QString TorrentModel::speed(const qint64 perSecond) { return perSecond > 0 ? tr("%1/s").arg(bytes(perSecond)) : QString(); }

QString TorrentModel::stateName(const Torrent::State state)
{
    switch (state)
    {
    case Torrent::State::Downloading: return tr("Downloading");
    case Torrent::State::Seeding: return tr("Seeding");
    case Torrent::State::Completed: return tr("Completed");
    case Torrent::State::Stopped: return tr("Stopped");
    case Torrent::State::Queued: return tr("Queued");
    case Torrent::State::Stalled: return tr("Stalled");
    case Torrent::State::Checking: return tr("Checking");
    case Torrent::State::Error: return tr("Error");
    case Torrent::State::Metadata: return tr("Metadata");
    case Torrent::State::Moving: return tr("Moving");
    }
    return {};
}

qint64 TorrentModel::secondsLeft(const Torrent &torrent)
{
    if (torrent.progress >= 1)
        return 0;
    // Without speed there is no end in sight: such rows sort after all others.
    return torrent.down > 0 ? qint64(double(torrent.size) * (1 - torrent.progress) / double(torrent.down)) : std::numeric_limits<qint64>::max();
}

QString TorrentModel::duration(const qint64 seconds)
{
    if (seconds <= 0)
        return {};
    if (seconds > 100 * 86400)
        return QStringLiteral("∞");
    if (seconds >= 86400)
        return tr("%1 d %2 h").arg(seconds / 86400).arg(seconds % 86400 / 3600);
    if (seconds >= 3600)
        return tr("%1 h %2 min").arg(seconds / 3600).arg(seconds % 3600 / 60);
    return seconds >= 60 ? tr("%1 min").arg(seconds / 60) : tr("%1 s").arg(seconds);
}

QString TorrentModel::text(const Torrent &torrent, const int column) const
{
    switch (column)
    {
    case Name: return torrent.name;
    case Size: return torrent.size > 0 ? bytes(torrent.size) : QString(); // not known before the details have come
    case Progress: return percent(torrent.progress);
    case Status: return stateName(torrent.state);
    case Seeds: return QString::number(torrent.seeds);
    case Peers: return QString::number(torrent.peers);
    case Down: return speed(torrent.down);
    case Up: return speed(torrent.up);
    case Eta: return duration(secondsLeft(torrent));
    case Ratio: return QLocale().toString(torrent.ratio, 'f', 2);
    case Category: return torrent.category;
    case Added: return QLocale().toString(QDateTime::fromSecsSinceEpoch(torrent.added), QLocale::ShortFormat);
    }
    return {};
}
