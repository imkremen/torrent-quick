#pragma once

#include <QAbstractListModel>
#include <QtQmlIntegration>

/**
 * Nothing but a number of rows, whose content the delegates find by their index. A plain number as the model of a view
 * makes it forget where it was scrolled to whenever the number changes; this only adds or takes away at the end.
 */
class Rows : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged)

public:
    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : m_count; }
    QVariant data(const QModelIndex &, int) const override { return {}; }
    int count() const { return m_count; }
    void setCount(const int count)
    {
        if (count == m_count || count < 0)
            return;
        if (count > m_count)
        {
            beginInsertRows({}, m_count, count - 1);
            m_count = count;
            endInsertRows();
        }
        else
        {
            beginRemoveRows({}, count, m_count - 1);
            m_count = count;
            endRemoveRows();
        }
        emit countChanged();
    }

signals:
    void countChanged();

private:
    int m_count = 0;
};
