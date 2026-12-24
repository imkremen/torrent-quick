#include "torrentmodel.h"

#include <algorithm>
#include <compare>
#include <limits>
#include <numeric>
#include <utility>

#include <QDateTime>
#include <QHash>
#include <QLocale>

namespace
{
    enum class Kind { Text, Number, Date };

    Kind kindOf(const int column)
    {
        using M = TorrentModel;
        switch (column)
        {
        case M::Name: case M::Category: case M::Tags: case M::Tracker: case M::Folder: case M::UnfinishedFolder: case M::HashV1: case M::HashV2:
            return Kind::Text;
        case M::Added: case M::Created: case M::Finished: case M::SeenComplete:
            return Kind::Date;
        default:
            return Kind::Number;
        }
    }

    QString wordsOf(const Torrent &torrent, const int column)
    {
        using M = TorrentModel;
        switch (column)
        {
        case M::Name: return torrent.name;
        case M::Category: return torrent.category;
        case M::Tags: return torrent.tags.join(QStringLiteral(", "));
        case M::Tracker: return torrent.tracker;
        case M::Folder: return torrent.folder;
        case M::UnfinishedFolder: return torrent.unfinishedFolder;
        case M::HashV1: return torrent.hashV1;
        case M::HashV2: return torrent.hashV2;
        }
        return {};
    }

    /** What the column is ordered by. */
    double numberOf(const Torrent &torrent, const int column)
    {
        using M = TorrentModel;
        const auto withoutLast = [](const double value) { return value > 0 ? value : std::numeric_limits<double>::max(); };
        switch (column)
        {
        case M::Size: return double(torrent.size);
        case M::Progress: return torrent.progress;
        case M::Status: return int(torrent.state);
        case M::Seeds: return torrent.seeds;
        case M::Peers: return torrent.peers;
        case M::Down: return double(torrent.down);
        case M::Up: return double(torrent.up);
        case M::Eta: return double(M::secondsLeft(torrent));
        case M::Ratio: return torrent.ratio;
        case M::Added: return double(torrent.added);
        case M::Queue: return withoutLast(torrent.queue);
        case M::Popularity: return torrent.popularity;
        case M::Created: return double(torrent.created);
        case M::Finished: return double(torrent.finished);
        case M::DownLimit: return withoutLast(double(torrent.downLimit));
        case M::UpLimit: return withoutLast(double(torrent.upLimit));
        case M::Downloaded: return double(torrent.downloaded);
        case M::Uploaded: return double(torrent.uploaded);
        case M::SessionDown: return double(torrent.sessionDown);
        case M::SessionUp: return double(torrent.sessionUp);
        case M::Remaining: return double(torrent.remaining);
        case M::TimeActive: return double(torrent.timeActive);
        case M::Have: return double(torrent.have);
        case M::RatioLimit: return withoutLast(torrent.ratioLimit);
        case M::SeenComplete: return double(torrent.seenComplete);
        case M::LastActivity: return torrent.sinceActivity >= 0 ? double(torrent.sinceActivity) : std::numeric_limits<double>::max();
        case M::TotalSize: return double(torrent.totalSize);
        case M::Availability: return torrent.availability;
        case M::Reannounce: return double(torrent.reannounce);
        case M::Private: return torrent.isPrivate;
        }
        return 0;
    }

    bool differs(const Torrent &before, const Torrent &now, const int column)
    {
        using M = TorrentModel;
        switch (column)
        {
        // The state gives the icon beside the name its shape and colours the progress.
        case M::Name: return before.name != now.name || before.state != now.state;
        case M::Progress: return before.progress != now.progress || before.state != now.state;
        case M::Seeds: return before.seeds != now.seeds || before.seedsAll != now.seedsAll;
        case M::Peers: return before.peers != now.peers || before.peersAll != now.peersAll;
        case M::Tags: return before.tags != now.tags;
        default: return kindOf(column) == Kind::Text ? wordsOf(before, column) != wordsOf(now, column) : numberOf(before, column) != numberOf(now, column);
        }
    }
}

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
        if (m_hideZero && kindOf(column) != Kind::Text && column != Progress && numberOf(torrent, column) == 0 && (m_hideZero == 1 || torrent.state == Torrent::State::Stopped))
            return QString();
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
        , tr("Download"), tr("Upload"), tr("Time left"), tr("Ratio"), tr("Category"), tr("Added")
        , tr("Queue"), tr("Popularity"), tr("Tags"), tr("Made"), tr("Finished"), tr("Tracker"), tr("Download limit"), tr("Upload limit")
        , tr("Downloaded"), tr("Uploaded"), tr("Downloaded now"), tr("Uploaded now"), tr("Remaining"), tr("Time active"), tr("Folder")
        , tr("Folder until finished"), tr("Have"), tr("Ratio limit"), tr("Last seen complete"), tr("Last activity"), tr("Whole size")
        , tr("Availability"), tr("Hash v1"), tr("Hash v2"), tr("Next announce"), tr("Private")};
    static_assert(std::size(names) == ColumnCount);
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
        emit dataChanged(index(change.first, change.columns.first), index(change.last, change.columns.last));
}

TorrentModel::Columns TorrentModel::changed(const Torrent &before, const Torrent &now) const
{
    Columns places;
    if (before == now)
        return places;
    for (int place = 0; place < ColumnCount; ++place)
    {
        const int column = m_order.at(place);
        if (!m_hidden.contains(column) && differs(before, now, column))
            places = {std::min(places.first, place), place};
    }
    return places;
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

void TorrentModel::setTracker(const QString &tracker)
{
    if (tracker == m_tracker)
        return;
    m_tracker = tracker;
    arrange();
    emit filterChanged();
}

void TorrentModel::setHiddenColumns(const QList<int> &hidden)
{
    if (hidden == m_hidden)
        return;
    m_hidden = hidden;
    emit hiddenColumnsChanged();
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
    const bool first = kindOf(column) != Kind::Text && column != Status && column != Queue;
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

namespace
{
    /** Whether one of the lines passes; without any everything does. */
    template <typename Passes>
    bool any(const QString &lines, Passes passes)
    {
        if (lines.isEmpty())
            return true;
        for (const QStringView one : QStringTokenizer(lines, u'\n'))
        {
            if (passes(one))
                return true;
        }
        return false;
    }
}

bool TorrentModel::accepts(const Torrent &torrent) const
{
    return passes(torrent, m_filter)
        && any(m_category, [&](const QStringView one) { return torrent.category == one.sliced(1); })
        && any(m_tag, [&](const QStringView one) { return one.size() == 1 ? torrent.tags.isEmpty() : torrent.tags.contains(one.sliced(1)); })
        && any(m_tracker, [&](const QStringView one)
        {
            return one.startsWith(u'!') ? (torrent.trackerTrouble & one.sliced(1).toInt()) != 0
                : one.size() == 1 ? torrent.trackers.isEmpty() : torrent.trackers.contains(one.sliced(1));
        })
        && std::ranges::all_of(m_words, [&](const QString &word) { return torrent.name.contains(word, Qt::CaseInsensitive); });
}

bool TorrentModel::before(const Row &left, const Row &right) const
{
    const Torrent &a = m_torrents.at(left.at);
    const Torrent &b = m_torrents.at(right.at);
    const std::partial_ordering order = kindOf(m_column) == Kind::Text
        ? std::partial_ordering(m_collator.compare(wordsOf(a, m_column), wordsOf(b, m_column)) <=> 0) : numberOf(a, m_column) <=> numberOf(b, m_column);
    // Equal rows need an order of their own, or they would jump at every update.
    if (order == 0)
        return a.id < b.id;
    return m_descending ? order > 0 : order < 0;
}

bool TorrentModel::isNumeric(const int column)
{
    return kindOf(column) == Kind::Number && column != Progress && column != Status && column != Private;
}

namespace
{
    /** Among words that go from right to left, a number and its Latin unit would change places. */
    QString inOnePiece(const QString &text)
    {
        return QLocale().textDirection() == Qt::RightToLeft ? QChar(0x200e) + text : text;
    }
}

QString TorrentModel::bytes(const qint64 count)
{
    if (count < 1024)
        return tr("%1 B").arg(count);
    // Qt writes the units of only some languages.
    const QStringList units {tr("KiB"), tr("MiB"), tr("GiB"), tr("TiB"), tr("PiB")};
    double value = double(count) / 1024;
    qsizetype unit = 0;
    for (; value >= 1023.95 && unit < units.size() - 1; ++unit)
        value /= 1024;
    return inOnePiece(QLocale().toString(value, 'f', 1) + u' ' + units.at(unit));
}
QString TorrentModel::percent(const double progress)
{
    return QLocale().toString(std::floor(progress * 1000) / 10, 'f', progress >= 1 ? 0 : 1) + u'%';
}

QString TorrentModel::speed(const qint64 perSecond) { return perSecond > 0 ? rate(perSecond) : QString(); }

QString TorrentModel::rate(const qint64 perSecond)
{
    if (!s_bits)
        return tr("%1/s").arg(bytes(perSecond));
    const double kilo = double(perSecond) * 8 / 1000;
    const auto text = [](const double value) { return QLocale().toString(value, 'f', 1); };
    if (kilo < 999.95)
        return inOnePiece(tr("%1 kbit/s").arg(text(kilo)));
    return inOnePiece(kilo < 999'950 ? tr("%1 Mbit/s").arg(text(kilo / 1000)) : tr("%1 Gbit/s").arg(text(kilo / 1'000'000)));
}

void TorrentModel::setBits(const bool bits)
{
    if (bits == s_bits)
        return;
    s_bits = bits;
    readAgain(0, int(m_rows.size()) - 1);
    emit bitsChanged();
}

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
    if (seconds == std::numeric_limits<qint64>::max())
        return QStringLiteral("∞");
    if (seconds >= 86400)
        return tr("%1 d %2 h").arg(seconds / 86400).arg(seconds % 86400 / 3600);
    if (seconds >= 3600)
        return tr("%1 h %2 min").arg(seconds / 3600).arg(seconds % 3600 / 60);
    return seconds >= 60 ? tr("%1 min").arg(seconds / 60) : tr("%1 s").arg(seconds);
}

QString TorrentModel::date(const qint64 seconds) { return seconds > 0 ? QLocale().toString(QDateTime::fromSecsSinceEpoch(seconds), QLocale::ShortFormat) : QString(); }

QString TorrentModel::ratio(const double value)
{
    // The engine says 9999 when nothing was downloaded that could be shared back.
    return value < 0 || value >= 9999 ? QStringLiteral("∞") : QLocale().toString(value, 'f', 2);
}

QString TorrentModel::text(const Torrent &torrent, const int column) const
{
    const auto known = [](const int here, const int all) { return all < 0 ? QString::number(here) : QStringLiteral("%1 (%2)").arg(here).arg(all); };
    const auto limit = [](const qint64 value) { return value > 0 ? speed(value) : QStringLiteral("∞"); };
    const auto size = [](const qint64 value) { return value > 0 ? bytes(value) : QString(); }; // not known before the details have come
    switch (column)
    {
    case Size: return size(torrent.size);
    case Progress: return percent(torrent.progress);
    case Status: return stateName(torrent.state);
    case Seeds: return known(torrent.seeds, torrent.seedsAll);
    case Peers: return known(torrent.peers, torrent.peersAll);
    case Down: return speed(torrent.down);
    case Up: return speed(torrent.up);
    case Eta: return secondsLeft(torrent) > 100 * 86400 ? QStringLiteral("∞") : duration(secondsLeft(torrent));
    case Ratio: return ratio(torrent.ratio);
    case Added: return date(torrent.added);
    case Queue: return torrent.queue > 0 ? QString::number(torrent.queue) : QString();
    case Popularity: return QLocale().toString(torrent.popularity, 'f', 2);
    case Created: return date(torrent.created);
    case Finished: return date(torrent.finished);
    case DownLimit: return limit(torrent.downLimit);
    case UpLimit: return limit(torrent.upLimit);
    case Downloaded: return bytes(torrent.downloaded);
    case Uploaded: return bytes(torrent.uploaded);
    case SessionDown: return bytes(torrent.sessionDown);
    case SessionUp: return bytes(torrent.sessionUp);
    case Remaining: return size(torrent.remaining);
    case TimeActive: return duration(torrent.timeActive);
    case Have: return bytes(torrent.have);
    case RatioLimit: return ratio(torrent.ratioLimit);
    case SeenComplete: return date(torrent.seenComplete);
    case LastActivity: return torrent.sinceActivity < 0 ? tr("Never") : torrent.sinceActivity < 60 ? tr("Now") : tr("%1 ago").arg(duration(torrent.sinceActivity));
    case TotalSize: return size(torrent.totalSize);
    case Availability: return torrent.availability < 0 ? QString() : QLocale().toString(torrent.availability, 'f', 3);
    case Reannounce: return duration(torrent.reannounce);
    case Private: return torrent.isPrivate ? tr("Yes") : tr("No");
    default: return wordsOf(torrent, column);
    }
}
