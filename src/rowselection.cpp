#include "rowselection.h"

RowSelection::RowSelection(QAbstractItemModel *model, QObject *parent)
    : QItemSelectionModel(model, parent)
{
    connect(this, &QItemSelectionModel::selectionChanged, this, &RowSelection::note);
    connect(this, &QItemSelectionModel::currentChanged, this, &RowSelection::note);
    // After an update the same torrents may stand in other rows.
    connect(model, &QAbstractItemModel::layoutChanged, this, &RowSelection::note);
    connect(model, &QAbstractItemModel::rowsInserted, this, &RowSelection::note);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &RowSelection::note);
    connect(model, &QAbstractItemModel::rowsMoved, this, &RowSelection::note);
}

void RowSelection::note()
{
    m_count = 0;
    for (const QItemSelectionRange &range : selection())
        m_count += range.height();
    ++m_revision;
    emit changed();
}

bool RowSelection::contains(const int row) const
{
    return row >= 0 && row < model()->rowCount() && isSelected(model()->index(row, 0));
}

void RowSelection::extendTo(const int row, const SelectionFlags flags)
{
    const int from = m_anchor.isValid() ? m_anchor.row() : row;
    select(QItemSelection(model()->index(std::min(from, row), 0), model()->index(std::max(from, row), 0)), flags | Rows);
    setCurrentIndex(model()->index(row, 0), NoUpdate);
}

void RowSelection::click(const int row, const bool toggle, const bool extend)
{
    if (row < 0 || row >= model()->rowCount())
    {
        if (!toggle && !extend)
            clearSelection();
        return;
    }

    const QModelIndex index = model()->index(row, 0);
    if (extend && m_anchor.isValid())
    {
        extendTo(row, toggle ? Select : ClearAndSelect);
        return;
    }
    m_anchor = index;
    setCurrentIndex(index, (toggle ? Toggle : ClearAndSelect) | Rows);
}

void RowSelection::press(const int row)
{
    if (contains(row))
        setCurrentIndex(model()->index(row, 0), NoUpdate);
    else
        click(row, false, false);
}

void RowSelection::move(const int by, const bool extend)
{
    const int rows = model()->rowCount();
    if (rows == 0)
        return;
    const int from = currentRow();
    // With no row yet: the first or the last, whichever the step comes to from outside; Home and End mean what they say.
    const int row = from < 0 ? ((by > 0) == (std::abs(by) < rows) ? 0 : rows - 1) : int(std::clamp<qint64>(qint64(from) + by, 0, rows - 1));
    click(row, false, extend);
}

void RowSelection::walk(const int by)
{
    const int rows = model()->rowCount();
    if (rows > 0)
        setCurrentIndex(model()->index(int(std::clamp<qint64>(qint64(currentRow()) + by, 0, rows - 1)), 0), NoUpdate);
}

void RowSelection::all()
{
    if (const int rows = model()->rowCount(); rows > 0)
        select(QItemSelection(model()->index(0, 0), model()->index(rows - 1, 0)), ClearAndSelect | Rows);
}
