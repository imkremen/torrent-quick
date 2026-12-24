#include "demo.h"

#include <QDir>

using namespace Qt::Literals;

Demo::Demo(const int count, QObject *parent)
    : Demo(new DemoList(count), parent)
{
}

Demo::Demo(DemoList *torrents, QObject *parent)
    : Engine(torrents, new DemoAdding(torrents), parent)
    , m_torrents(torrents)
    , m_fresh(static_cast<DemoAdding *>(adding()))
{
    m_settings = {{u"folder"_s, QDir::homePath()}, {u"downloadLimit"_s, 0}, {u"uploadLimit"_s, 0}, {u"queueing"_s, false}, {u"active"_s, 3}, {u"ratio"_s, -1.0}, {u"port"_s, 6881}, {u"lsd"_s, true}, {u"trackers"_s, QString()}};
    setReady();
    connect(&m_timer, &QTimer::timeout, this, &Demo::tick);
    m_timer.start(1000);
}

void Demo::tick()
{
    if (m_paused)
        return;
    const auto [down, up] = m_torrents->tick();
    speeds()->add({down * 1.05f, up * 1.06f, down, up, down * 0.03f, up * 0.04f, 9000, 7000, 300, 200});
}

QList<Setting> Demo::settingList() const
{
    using Kind = Setting::Kind;
    QList<Setting> list;
    const auto add = [&](const QString &page, const QString &group, const Kind kind, const QString &key, const QString &name, const double most = 0, const QString &needs = {})
    {
        list.append({key, page, group, name, {}, kind, key == u"port" ? 1.0 : 0.0, most, key == u"ratio", needs, {}, [this, key] { return m_settings.value(key); }, {}});
    };
    add(tr("Downloads"), tr("Where files go"), Kind::Folder, u"folder"_s, tr("Folder for new torrents"));
    add(tr("Speed"), tr("Limits"), Kind::Number, u"downloadLimit"_s, tr("Download, at most"), 2'000'000);
    add(tr("Speed"), tr("Limits"), Kind::Number, u"uploadLimit"_s, tr("Upload, at most"), 2'000'000);
    add(tr("Queue and seeding"), tr("Queue"), Kind::Switch, u"queueing"_s, tr("Torrents wait for each other"));
    add(tr("Queue and seeding"), tr("Queue"), Kind::Number, u"active"_s, tr("Downloads at a time"), 10'000, u"queueing"_s);
    add(tr("Queue and seeding"), tr("Seeding"), Kind::Real, u"ratio"_s, tr("Seed up to a ratio of"), 9998);
    add(tr("Network"), tr("Connections"), Kind::Number, u"port"_s, tr("Port"), 65535);
    add(tr("Network"), tr("Finding peers"), Kind::Switch, u"lsd"_s, tr("Find peers in the local network"));
    add(tr("Network"), tr("Finding peers"), Kind::Lines, u"trackers"_s, tr("Trackers for new torrents"));
    return list;
}

QString Demo::apply(const QList<Setting> &changed, const QVariantMap &values)
{
    for (const Setting &setting : changed)
        m_settings[setting.key] = values.value(setting.key);
    m_torrents->setQueueing(m_settings.value(u"queueing"_s).toBool());
    m_fresh->setFolder(m_settings.value(u"folder"_s).toString());
    return {};
}

void Demo::setPaused(const bool paused)
{
    m_paused = paused;
    emit modeChanged();
}

void Demo::setSlow(const bool slow)
{
    m_slow = slow;
    emit modeChanged();
}

QVariantList Demo::journal(const QString &kind) const
{
    QVariantList lines;
    const QStringList levels {tr("Usual"), tr("Note"), tr("Warning"), tr("Error")};
    for (int at = 0; at < 30; ++at)
    {
        const QString time = u"2026-12-23 10:%1"_s.arg(at, 2, 10, QChar(u'0'));
        const int level = at % 7 == 3 ? 2 : at % 11 == 5 ? 3 : at % 2;
        const QStringList cells = kind == u"peers" ? QStringList {time, u"192.0.2.%1"_s.arg(at), tr("Banned by hand")} : QStringList {time, levels.at(level), tr("Something has happened, number %1").arg(at)};
        lines.append(QVariantMap {{u"id"_s, QString::number(at)}, {u"fixed"_s, false}, {u"level"_s, level}, {u"cells"_s, cells}, {u"keys"_s, QVariantList {at, cells.at(1), cells.at(2)}}});
    }
    return lines;
}

QVariantList Demo::statistics() const
{
    return {QVariantMap {{u"name"_s, tr("Of all time")}}, QVariantMap {{u"name"_s, tr("Downloaded")}, {u"value"_s, u"1.4 TiB"_s}}, QVariantMap {{u"name"_s, tr("Uploaded")}, {u"value"_s, u"2.1 TiB"_s}}
        , QVariantMap {{u"name"_s, tr("Ratio")}, {u"value"_s, u"1.50"_s}}};
}

void Demo::setPassword(const QString &password)
{
    m_password = password;
    m_locked = m_locked && hasPassword();
    emit lockedChanged();
}

void Demo::lock()
{
    if (!hasPassword())
        return;
    m_locked = true;
    emit lockedChanged();
}

bool Demo::unlock(const QString &password)
{
    if (hasPassword() && password != m_password)
        return false;
    m_locked = false;
    emit lockedChanged();
    return true;
}

QVariantMap Demo::otherProgram(const QString &) const
{
    return {{u"folder"_s, u"/home/somebody/qBittorrent"_s}, {u"torrents"_s, 12}, {u"categories"_s, 3}, {u"feeds"_s, 0}, {u"rules"_s, 1}, {u"settings"_s, true}};
}

QString Demo::takeOver(const QVariantMap &wanted)
{
    m_takeover = wanted;
    return {};
}
