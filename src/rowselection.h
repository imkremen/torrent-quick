#pragma once

#include <QItemSelectionModel>
#include <QtQmlIntegration>

/** Selection of whole rows as every system does it: click, Ctrl, Shift, arrows. */
class RowSelection final : public QItemSelectionModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes with the engine")
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int currentRow READ currentRow NOTIFY changed)
    /** Counts changes, for bindings that ask about single rows. */
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    explicit RowSelection(QAbstractItemModel *model, QObject *parent = nullptr);

    int count() const { return m_count; }
    int currentRow() const { return currentIndex().row(); }
    int revision() const { return m_revision; }

    Q_INVOKABLE bool contains(int row) const;
    /** toggle: Ctrl (Cmd on macOS); extend: Shift. */
    Q_INVOKABLE void click(int row, bool toggle, bool extend);
    /** For the right button: a click on a selected row leaves the selection as it is. */
    Q_INVOKABLE void press(int row);
    Q_INVOKABLE void move(int by, bool extend);
    /** Goes to another row without selecting it; then a toggling click on the current row selects single ones. */
    Q_INVOKABLE void walk(int by);
    Q_INVOKABLE void all();

signals:
    void changed();

private:
    void extendTo(int row, SelectionFlags flags);
    void note();

    QPersistentModelIndex m_anchor;
    int m_count = 0;
    int m_revision = 0;
};
