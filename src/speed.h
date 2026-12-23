#pragma once

#include <array>

#include <QDateTime>
#include <QQuickPaintedItem>

/** The speeds of the last day: every second of the last half hour, every minute before that. */
class SpeedLog : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Comes with the engine")

public:
    /** Without the first two all are parts of these; the ones for downloading are even. */
    enum Series { Down, Up, PayloadDown, PayloadUp, OverheadDown, OverheadUp, DhtDown, DhtUp, TrackerDown, TrackerUp, SeriesCount };
    Q_ENUM(Series)
    using Speeds = std::array<float, SeriesCount>;
    struct Sample
    {
        qint64 at; // seconds
        Speeds speeds;
    };

    using QObject::QObject;

    void add(const Speeds &speeds, qint64 at = QDateTime::currentSecsSinceEpoch());
    const QList<Sample> &samples(int period) const { return period <= fineSeconds ? m_fine : m_coarse; }

    static constexpr int fineSeconds = 1800;

signals:
    void changed();

private:
    QList<Sample> m_fine;
    QList<Sample> m_coarse;
    Sample m_minute {};
    int m_inMinute = 0;
};

class SpeedGraph : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(SpeedLog *log MEMBER m_log WRITE setLog NOTIFY looksChanged)
    /** How much is shown, in seconds. */
    Q_PROPERTY(int period MEMBER m_period NOTIFY looksChanged)
    /** By series: its colour, or a transparent one for those not shown. */
    Q_PROPERTY(QList<QColor> colors MEMBER m_colors NOTIFY looksChanged)
    Q_PROPERTY(QColor ink MEMBER m_ink NOTIFY looksChanged)
    Q_PROPERTY(QColor line MEMBER m_line NOTIFY looksChanged)
    Q_PROPERTY(int textSize MEMBER m_textSize NOTIFY looksChanged)

public:
    explicit SpeedGraph(QQuickItem *parent = nullptr);

    void setLog(SpeedLog *log);
    void paint(QPainter *painter) override;

    /** The least round speed that is not below: 1, 2 or 5 with zeros, in KiB, MiB or GiB. */
    static double roundSpeed(double speed);

signals:
    void looksChanged();

private:
    SpeedLog *m_log = nullptr;
    int m_period = 300;
    QList<QColor> m_colors;
    QColor m_ink;
    QColor m_line;
    int m_textSize = 12;
};
