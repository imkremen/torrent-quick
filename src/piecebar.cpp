#include "piecebar.h"

#include <cmath>

#include <QImage>
#include <QPainter>
#include <QPainterPath>

PieceBar::PieceBar(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &PieceBar::changed, this, [this] { update(); });
}

void PieceBar::setValues(const QList<float> &values)
{
    if (values == m_values)
        return;
    m_values = values;
    emit changed();
}

void PieceBar::paint(QPainter *painter)
{
    painter->setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(0, 0, width(), height()), 3, 3);
    painter->fillPath(shape, m_ground);
    const int columns = int(std::ceil(width() * painter->device()->devicePixelRatio()));
    if (m_values.isEmpty() || columns <= 0)
        return;

    const float most = std::max(1.0f, *std::ranges::max_element(m_values));
    QImage image {columns, 1, QImage::Format_ARGB32_Premultiplied};
    const double pieces = double(m_values.size()) / columns;
    for (int x = 0; x < columns; ++x)
    {
        const auto first = qsizetype(x * pieces);
        const auto last = std::clamp<qsizetype>(qsizetype(std::ceil((x + 1) * pieces)), first + 1, m_values.size());
        float sum = 0;
        bool loading = false;
        for (qsizetype piece = first; piece < last; ++piece)
        {
            sum += std::max(0.0f, m_values.at(piece));
            loading |= m_values.at(piece) < 0;
        }
        QColor color = m_color;
        color.setAlphaF(sum / (float(last - first) * most));
        image.setPixelColor(x, 0, loading ? m_loading : color);
    }
    painter->setClipPath(shape);
    painter->drawImage(QRectF(0, 0, width(), height()), image);
}
