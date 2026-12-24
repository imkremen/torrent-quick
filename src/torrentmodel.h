#pragma once

#include <QAbstractTableModel>
#include <QCollator>

#include "torrent.h"

/**
 * The torrents that pass the chosen filter and the search, in the chosen order.
 *
 * It takes whole snapshots of the engine. Whatever changes, views hear of it in four steps at most,
 * while QSortFilterProxyModel tells about every scattered row and gets slow with thousands of them.
 */
class TorrentModel : public QAbstractTableModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes with the engine")
    Q_PROPERTY(int filter READ filter WRITE setFilter NOTIFY filterChanged)
    /** Empty: any; "=": those without one; "=name": those with this one. Several, one on a line, are those with any of them. */
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY filterChanged)
    Q_PROPERTY(QString tag READ tag WRITE setTag NOTIFY filterChanged)
    /** As above, or "!" and the number of a Torrent::Trouble. */
    Q_PROPERTY(QString tracker READ tracker WRITE setTracker NOTIFY filterChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(int orderColumn READ orderColumn NOTIFY orderChanged)
    Q_PROPERTY(bool descending READ descending NOTIFY orderChanged)
    /**
     * The columns by the place they stand at; the column of an index is a place.
     * TableView could move columns itself, but in Qt 6.12.1 it then crashes when a row is added.
     */
    Q_PROPERTY(QList<int> columnOrder READ columnOrder WRITE setColumnOrder NOTIFY columnOrderChanged)
    /** Nobody is told of changes in these. */
    Q_PROPERTY(QList<int> hiddenColumns READ hiddenColumns WRITE setHiddenColumns NOTIFY hiddenColumnsChanged)
    /** Zeros are shown (0), left out (1), or left out for stopped torrents (2). */
    Q_PROPERTY(int hideZero MEMBER m_hideZero NOTIFY hideZeroChanged)
    Q_PROPERTY(int shown READ shown NOTIFY shownChanged)
    /** Speeds in kbit/s and so on, as those who sell connections count; sizes stay in bytes. The same for the whole program. */
    Q_PROPERTY(bool bits READ bits WRITE setBits NOTIFY bitsChanged)

public:
    enum Column { Name, Size, Progress, Status, Seeds, Peers, Down, Up, Eta, Ratio, Category, Added
        , Queue, Popularity, Tags, Created, Finished, Tracker, DownLimit, UpLimit, Downloaded, Uploaded, SessionDown, SessionUp, Remaining
        , TimeActive, Folder, UnfinishedFolder, Have, RatioLimit, SeenComplete, LastActivity, TotalSize, Availability, HashV1, HashV2
        , Reannounce, Private, ColumnCount }; // new ones go to the end, as windows remember them by number
    enum Role { StateRole = Qt::UserRole + 1, ProgressRole, NumericRole, ColumnRole };
    enum Filter { All, Downloading, Seeding, Completed, Running, Stopped, Active, Checking, Errored, FilterCount };
    Q_ENUM(Filter)

    explicit TorrentModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void update(const QList<Torrent> &torrents);
    /** -1 when it is not shown. */
    int rowOf(int id) const;
    const Torrent &at(int row) const { return m_torrents.at(m_rows.at(row).at); }

    int filter() const { return m_filter; }
    void setFilter(int filter);
    QString category() const { return m_category; }
    void setCategory(const QString &category);
    QString tag() const { return m_tag; }
    void setTag(const QString &tag);
    QString tracker() const { return m_tracker; }
    void setTracker(const QString &tracker);
    QString search() const { return m_words.join(u' '); }
    void setSearch(const QString &search);
    int orderColumn() const { return m_column; }
    bool descending() const { return m_descending; }
    QList<int> columnOrder() const { return m_order; }
    /** Nothing happens when it does not hold every column once. */
    QList<int> hiddenColumns() const { return m_hidden; }
    void setHiddenColumns(const QList<int> &hidden);
    void setColumnOrder(const QList<int> &order);
    int shown() const { return int(m_rows.size()); }
    static bool bits() { return s_bits; }
    void setBits(bool bits);

    /** Orders by a column; the second time the other way round. */
    Q_INVOKABLE void orderBy(int column);
    Q_INVOKABLE static QString title(int column);
    /** Has views read these rows once more. */
    Q_INVOKABLE void readAgain(int first, int last);
    Q_INVOKABLE int stateOf(int row) const { return row >= 0 && row < rowCount() ? int(at(row).state) : -1; }
    Q_INVOKABLE QString text(int row, int column) const { return text(at(row), column); }

    /** For names: in the order of the language, 2 before 10. */
    static QCollator collator();
    static bool passes(const Torrent &torrent, int filter);
    static bool isNumeric(int column);
    static QString bytes(qint64 count);
    /** Rounded down: 100 % must mean that nothing is missing. */
    static QString percent(double progress);
    /** Nothing when nothing moves. */
    static QString speed(qint64 perSecond);
    static QString rate(qint64 perSecond);
    static QString stateName(Torrent::State state);
    static qint64 secondsLeft(const Torrent &torrent);
    static QString duration(qint64 seconds);
    static QString date(qint64 seconds);
    static QString ratio(double value);

signals:
    void hideZeroChanged();
    void bitsChanged();
    void filterChanged();
    void searchChanged();
    void orderChanged();
    void columnOrderChanged();
    void hiddenColumnsChanged();
    void shownChanged();

private:
    static inline bool s_bits = false;
    int m_hideZero = 0;
    struct Row
    {
        int id = 0;
        qsizetype at = 0; // the place in m_torrents
        bool operator==(const Row &) const = default;
    };

    /** From the first to the last; none when the last is before the first. */
    struct Columns
    {
        int first = ColumnCount;
        int last = -1;
        bool operator==(const Columns &) const = default;
    };

    /** The places at which views show something else now. */
    Columns changed(const Torrent &before, const Torrent &now) const;
    QString text(const Torrent &torrent, int column) const;
    bool accepts(const Torrent &torrent) const;
    bool before(const Row &left, const Row &right) const;
    /** Brings the rows into line with torrents, filter, search and order. */
    void arrange();
    /** Shows the same rows in another order. */
    void reorder(const QList<Row> &rows);

    QList<Torrent> m_torrents;
    qsizetype m_present = 0; // how many of them the engine still has
    QList<Row> m_rows;
    int m_filter = All;
    QString m_category;
    QString m_tag;
    QString m_tracker;
    QStringList m_words;
    QList<int> m_order;
    QList<int> m_hidden;
    int m_column = Added;
    bool m_descending = true;
    QCollator m_collator;
};
