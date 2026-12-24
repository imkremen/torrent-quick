#include "speed.h"

#include <cmath>

#include <QPainter>

#include "torrentmodel.h"

void SpeedLog::add(const Speeds &speeds, const qint64 at)
{
    if (!m_fine.isEmpty() && at <= m_fine.last().at)
        return;
    m_fine.append({at, speeds});
    while (m_fine.first().at < at - fineSeconds)
        m_fine.removeFirst();

    if (m_inMinute > 0 && at / 60 != m_minute.at / 60)
    {
        for (float &speed : m_minute.speeds)
            speed /= float(m_inMinute);
        m_coarse.append(m_minute);
        while (m_coarse.first().at < at - 86400)
            m_coarse.removeFirst();
        m_minute = {};
        m_inMinute = 0;
    }
    m_minute.at = at;
    for (size_t i = 0; i < speeds.size(); ++i)
        m_minute.speeds[i] += speeds[i];
    ++m_inMinute;
    emit changed();
}

SpeedGraph::SpeedGraph(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &SpeedGraph::looksChanged, this, [this] { update(); });
}

void SpeedGraph::setLog(SpeedLog *log)
{
    if (log == m_log)
        return;
    if (m_log)
        m_log->disconnect(this);
    m_log = log;
    if (log)
        connect(log, &SpeedLog::changed, this, [this] { if (isVisible()) update(); });
    emit looksChanged();
}

double SpeedGraph::roundSpeed(const double speed)
{
    const bool bits = TorrentModel::bits();
    double unit = bits ? 125 : 1024; // a kbit, in bytes
    while (speed > unit * 1000)
        unit *= bits ? 1000 : 1024;
    const double digits = std::pow(10, std::floor(std::log10(std::max(1.0, speed / unit))));
    for (const double step : {1.0, 2.0, 5.0, 10.0})
    {
        if (speed <= step * digits * unit)
            return step * digits * unit;
    }
    return speed;
}

void SpeedGraph::paint(QPainter *painter)
{
    if (!m_log || width() < 120 || height() < 40)
        return;
    const QList<SpeedLog::Sample> &samples = m_log->samples(m_period);
    const qint64 now = m_log->samples(0).isEmpty() ? 0 : m_log->samples(0).last().at;
    const auto shown = [&](const int series) { return series < m_colors.size() && m_colors.at(series).alpha() > 0; };

    double most = 1024;
    for (const SpeedLog::Sample &sample : samples)
    {
        if (sample.at < now - m_period)
            continue;
        for (int series = 0; series < SpeedLog::SeriesCount; ++series)
        {
            if (shown(series))
                most = std::max(most, double(sample.speeds[size_t(series)]));
        }
    }
    most = roundSpeed(most);

    QFont font = painter->font();
    font.setPixelSize(m_textSize);
    painter->setFont(font);
    const QFontMetricsF metrics {font};
    const double left = std::max(metrics.horizontalAdvance(TorrentModel::speed(qint64(most))), metrics.horizontalAdvance(TorrentModel::speed(qint64(most / 4)))) + 10;
    const QRectF area {left, metrics.height() / 2, width() - left - 2, height() - metrics.height() - 2};
    for (int step = 0; step <= 4; ++step)
    {
        const double y = area.bottom() - area.height() * step / 4;
        painter->setPen(m_line);
        painter->drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        painter->setPen(m_ink);
        painter->drawText(QRectF(0, y - metrics.height() / 2, left - 8, metrics.height()), Qt::AlignRight | Qt::AlignVCenter
            , step == 0 ? QStringLiteral("0") : TorrentModel::speed(qint64(most * step / 4)));
    }

    painter->setClipRect(area.adjusted(0, -2, 0, 2));
    // Backwards, so that the whole speeds lie above their parts.
    for (int series = SpeedLog::SeriesCount - 1; series >= 0; --series)
    {
        if (!shown(series))
            continue;
        QPolygonF line;
        for (const SpeedLog::Sample &sample : samples)
        {
            if (sample.at < now - m_period - 60)
                continue;
            line.append({area.right() - area.width() * double(now - sample.at) / m_period
                , area.bottom() - area.height() * std::min(1.0, double(sample.speeds[size_t(series)]) / most)});
        }
        painter->setPen(QPen(m_colors.at(series), 1.6, series < 4 ? Qt::SolidLine : Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
        painter->drawPolyline(line);
    }
}
