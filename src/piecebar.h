#pragma once

#include <QQuickPaintedItem>

/** A row of values, one for each piece of a torrent, squeezed into the width there is. */
class PieceBar : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    /** From 0 to the greatest; below 0: being downloaded just now. */
    Q_PROPERTY(QList<float> values MEMBER m_values WRITE setValues NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(QColor loading MEMBER m_loading NOTIFY changed)
    Q_PROPERTY(QColor ground MEMBER m_ground NOTIFY changed)

public:
    explicit PieceBar(QQuickItem *parent = nullptr);

    void setValues(const QList<float> &values);
    void paint(QPainter *painter) override;

signals:
    void changed();

private:
    QList<float> m_values;
    QColor m_color;
    QColor m_loading;
    QColor m_ground;
};
